#include "steam_net.hpp"
#include <algorithm>
#include <cctype>
#include <cstring>
#include <random>

namespace net {

static constexpr const char* GAME_TAG = "ascii_knight_souls";

SteamNetManager::~SteamNetManager() {
    Shutdown();
}

bool SteamNetManager::Init() {
    SteamErrMsg errMsg{};
    if (SteamAPI_InitEx(&errMsg) != k_ESteamAPIInitResult_OK) {
        m_steamInitialized = false;
        m_role = NetRole::OFFLINE_SOLO;
        m_statusText = "Steam not running - Solo Mode";
        return false;
    }

    m_steamInitialized = true;
    m_localSteamId = SteamUser()->GetSteamID().ConvertToUint64();
    const char* persona = SteamFriends()->GetPersonaName();
    m_localName = (persona && persona[0]) ? persona : "Ashen Knight";

    if (SteamNetworkingUtils()) {
        SteamNetworkingUtils()->InitRelayNetworkAccess();
    }

    m_statusText = "Steam Ready (Solo)";
    return true;
}

void SteamNetManager::Shutdown() {
    LeaveLobby();
    if (m_steamInitialized) {
        SteamAPI_Shutdown();
        m_steamInitialized = false;
    }
}

std::string SteamNetManager::GenerateRoomCode() {
    static const char* ALPHABET = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789"; // No 0/O/1/I
    std::random_device rd;
    std::mt19937 gen(rd());
    std::uniform_int_distribution<size_t> dist(0, 31);
    std::string code(6, 'A');
    for (int i = 0; i < 6; ++i) {
        code[i] = ALPHABET[dist(gen)];
    }
    return code;
}

void SteamNetManager::HostPublicLobby(int maxPlayers) {
    if (!m_steamInitialized) {
        m_statusText = "Cannot host: Steam not running";
        return;
    }
    LeaveLobby();
    m_roomCode = GenerateRoomCode();
    m_statusText = "Creating public lobby...";
    SteamAPICall_t hCall = SteamMatchmaking()->CreateLobby(k_ELobbyTypePublic, maxPlayers);
    m_callLobbyCreated.Set(hCall, this, &SteamNetManager::OnLobbyCreated);
}

void SteamNetManager::JoinLobbyByCode(const std::string& code) {
    if (!m_steamInitialized) {
        m_statusText = "Cannot join: Steam not running";
        return;
    }
    std::string upper;
    for (char c : code) {
        if (std::isalnum(static_cast<unsigned char>(c))) {
            upper.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(c))));
        }
    }
    if (upper.size() < 4) {
        m_statusText = "Enter a valid room code";
        return;
    }
    LeaveLobby();
    m_searchingByCode = true;
    m_targetCode = upper;
    m_statusText = "Searching for code " + upper + "...";

    SteamMatchmaking()->AddRequestLobbyListStringFilter("game", GAME_TAG, k_ELobbyComparisonEqual);
    SteamMatchmaking()->AddRequestLobbyListStringFilter("room_code", upper.c_str(), k_ELobbyComparisonEqual);
    SteamMatchmaking()->AddRequestLobbyListResultCountFilter(10);
    SteamAPICall_t hCall = SteamMatchmaking()->RequestLobbyList();
    m_callLobbyList.Set(hCall, this, &SteamNetManager::OnLobbyMatchList);
}

void SteamNetManager::RefreshPublicLobbies() {
    if (!m_steamInitialized) {
        m_statusText = "Steam not running";
        return;
    }
    m_searchingByCode = false;
    m_statusText = "Refreshing public lobbies...";
    SteamMatchmaking()->AddRequestLobbyListStringFilter("game", GAME_TAG, k_ELobbyComparisonEqual);
    SteamMatchmaking()->AddRequestLobbyListResultCountFilter(20);
    SteamAPICall_t hCall = SteamMatchmaking()->RequestLobbyList();
    m_callLobbyList.Set(hCall, this, &SteamNetManager::OnLobbyMatchList);
}

void SteamNetManager::JoinLobbyDirect(CSteamID lobbyId) {
    if (!m_steamInitialized || !lobbyId.IsValid()) return;
    LeaveLobby();
    m_statusText = "Joining lobby...";
    SteamAPICall_t hCall = SteamMatchmaking()->JoinLobby(lobbyId);
    m_callLobbyEnter.Set(hCall, this, &SteamNetManager::OnLobbyEnter);
}

void SteamNetManager::LeaveLobby() {
    CloseNetworkSockets();
    if (m_steamInitialized && m_currentLobby.IsValid()) {
        SteamMatchmaking()->LeaveLobby(m_currentLobby);
    }
    m_currentLobby = CSteamID();
    m_roomCode.clear();
    m_remoteKnights.clear();
    m_role = NetRole::OFFLINE_SOLO;
    if (m_steamInitialized) {
        m_statusText = "Steam Ready (Solo)";
    }
}

void SteamNetManager::OnLobbyCreated(LobbyCreated_t* pCallback, bool bIOFailure) {
    if (bIOFailure || !pCallback || pCallback->m_eResult != k_EResultOK) {
        m_statusText = "Failed to create lobby";
        m_role = NetRole::OFFLINE_SOLO;
        return;
    }

    m_currentLobby = CSteamID(pCallback->m_ulSteamIDLobby);
    SteamMatchmaking()->SetLobbyData(m_currentLobby, "game", GAME_TAG);
    SteamMatchmaking()->SetLobbyData(m_currentLobby, "room_code", m_roomCode.c_str());
    SteamMatchmaking()->SetLobbyData(m_currentLobby, "host_name", m_localName.c_str());

    m_role = NetRole::HOST;
    OpenHostListenSocket();
    m_statusText = "Hosting Public Lobby | CODE: " + m_roomCode;
}

void SteamNetManager::OnLobbyMatchList(LobbyMatchList_t* pCallback, bool bIOFailure) {
    m_publicLobbies.clear();
    if (bIOFailure || !pCallback) {
        m_statusText = "Lobby search failed";
        return;
    }

    uint32 count = pCallback->m_nLobbiesMatching;
    for (uint32 i = 0; i < count; ++i) {
        CSteamID id = SteamMatchmaking()->GetLobbyByIndex(static_cast<int>(i));
        PublicLobbyInfo info;
        info.lobbyId = id;
        const char* code = SteamMatchmaking()->GetLobbyData(id, "room_code");
        const char* host = SteamMatchmaking()->GetLobbyData(id, "host_name");
        info.roomCode = code ? code : "";
        info.hostName = (host && host[0]) ? host : "Knight";
        info.memberCount = SteamMatchmaking()->GetNumLobbyMembers(id);
        info.maxMembers = SteamMatchmaking()->GetLobbyMemberLimit(id);
        m_publicLobbies.push_back(info);
    }

    if (m_searchingByCode) {
        m_searchingByCode = false;
        if (m_publicLobbies.empty()) {
            m_statusText = "No lobby found for code " + m_targetCode;
        } else {
            JoinLobbyDirect(m_publicLobbies[0].lobbyId);
        }
    } else {
        m_statusText = "Found " + std::to_string(m_publicLobbies.size()) + " public lobbies";
    }
}

void SteamNetManager::OnLobbyEnter(LobbyEnter_t* pCallback, bool bIOFailure) {
    if (bIOFailure || !pCallback || pCallback->m_EChatRoomEnterResponse != k_EChatRoomEnterResponseSuccess) {
        m_statusText = "Failed to enter lobby";
        m_role = NetRole::OFFLINE_SOLO;
        return;
    }

    m_currentLobby = CSteamID(pCallback->m_ulSteamIDLobby);
    const char* code = SteamMatchmaking()->GetLobbyData(m_currentLobby, "room_code");
    m_roomCode = code ? code : "??????";

    CSteamID owner = SteamMatchmaking()->GetLobbyOwner(m_currentLobby);
    if (owner.ConvertToUint64() == m_localSteamId) {
        m_role = NetRole::HOST;
        OpenHostListenSocket();
        m_statusText = "Hosting Public Lobby | CODE: " + m_roomCode;
    } else {
        m_role = NetRole::CLIENT;
        ConnectToHost(owner);
        m_statusText = "Joined Lobby | CODE: " + m_roomCode;
    }
}

void SteamNetManager::OpenHostListenSocket() {
    CloseNetworkSockets();
    ISteamNetworkingSockets* sockets = SteamNetworkingSockets();
    if (!sockets) return;
    m_listenSocket = sockets->CreateListenSocketP2P(0, 0, nullptr);
    m_pollGroup = sockets->CreatePollGroup();
}

void SteamNetManager::ConnectToHost(CSteamID hostId) {
    CloseNetworkSockets();
    ISteamNetworkingSockets* sockets = SteamNetworkingSockets();
    if (!sockets) return;
    SteamNetworkingIdentity identity;
    identity.SetSteamID(hostId);
    m_hostConn = sockets->ConnectP2P(identity, 0, 0, nullptr);
}

void SteamNetManager::CloseNetworkSockets() {
    ISteamNetworkingSockets* sockets = m_steamInitialized ? SteamNetworkingSockets() : nullptr;
    if (sockets) {
        for (HSteamNetConnection c : m_clientConns) {
            sockets->CloseConnection(c, 0, "Closing", false);
        }
        if (m_hostConn != k_HSteamNetConnection_Invalid) {
            sockets->CloseConnection(m_hostConn, 0, "Leaving", false);
        }
        if (m_pollGroup != k_HSteamNetPollGroup_Invalid) {
            sockets->DestroyPollGroup(m_pollGroup);
        }
        if (m_listenSocket != k_HSteamListenSocket_Invalid) {
            sockets->CloseListenSocket(m_listenSocket);
        }
    }
    m_clientConns.clear();
    m_hostConn = k_HSteamNetConnection_Invalid;
    m_pollGroup = k_HSteamNetPollGroup_Invalid;
    m_listenSocket = k_HSteamListenSocket_Invalid;
}

void SteamNetManager::OnNetConnectionStatusChanged(SteamNetConnectionStatusChangedCallback_t* pInfo) {
    ISteamNetworkingSockets* sockets = SteamNetworkingSockets();
    if (!sockets || !pInfo) return;

    if (m_role == NetRole::HOST) {
        if (pInfo->m_info.m_hListenSocket == m_listenSocket &&
            pInfo->m_info.m_eState == k_ESteamNetworkingConnectionState_Connecting) {
            if (sockets->AcceptConnection(pInfo->m_hConn) == k_EResultOK) {
                sockets->SetConnectionPollGroup(pInfo->m_hConn, m_pollGroup);
                m_clientConns.push_back(pInfo->m_hConn);
            } else {
                sockets->CloseConnection(pInfo->m_hConn, 0, nullptr, false);
            }
        } else if (pInfo->m_info.m_eState == k_ESteamNetworkingConnectionState_ClosedByPeer ||
                   pInfo->m_info.m_eState == k_ESteamNetworkingConnectionState_ProblemDetectedLocally) {
            uint64_t peerId = pInfo->m_info.m_identityRemote.GetSteamID64();
            m_remoteKnights.erase(peerId);
            m_clientConns.erase(std::remove(m_clientConns.begin(), m_clientConns.end(), pInfo->m_hConn), m_clientConns.end());
            sockets->CloseConnection(pInfo->m_hConn, 0, nullptr, false);
        }
    } else if (m_role == NetRole::CLIENT) {
        if (pInfo->m_hConn == m_hostConn) {
            if (pInfo->m_info.m_eState == k_ESteamNetworkingConnectionState_ClosedByPeer ||
                pInfo->m_info.m_eState == k_ESteamNetworkingConnectionState_ProblemDetectedLocally) {
                m_statusText = "Disconnected from host";
                LeaveLobby();
            }
        }
    }
}

void SteamNetManager::Update() {
    if (!m_steamInitialized) return;
    SteamAPI_RunCallbacks();

    ISteamNetworkingSockets* sockets = SteamNetworkingSockets();
    if (!sockets) return;

    SteamNetworkingMessage_t* msgs[32];
    if (m_role == NetRole::HOST && m_pollGroup != k_HSteamNetPollGroup_Invalid) {
        int n = sockets->ReceiveMessagesOnPollGroup(m_pollGroup, msgs, 32);
        for (int i = 0; i < n; ++i) {
            HandlePacket(static_cast<const uint8_t*>(msgs[i]->m_pData), msgs[i]->m_cbSize, msgs[i]->m_conn);
            msgs[i]->Release();
        }
    } else if (m_role == NetRole::CLIENT && m_hostConn != k_HSteamNetConnection_Invalid) {
        int n = sockets->ReceiveMessagesOnConnection(m_hostConn, msgs, 32);
        for (int i = 0; i < n; ++i) {
            HandlePacket(static_cast<const uint8_t*>(msgs[i]->m_pData), msgs[i]->m_cbSize, msgs[i]->m_conn);
            msgs[i]->Release();
        }
    }
}

void SteamNetManager::HandlePacket(const uint8_t* data, uint32_t size, HSteamNetConnection fromConn) {
    if (size < 1) return;
    PacketType ptype = static_cast<PacketType>(data[0]);

    if (ptype == PacketType::PLAYER_STATE && size == sizeof(PktPlayerState)) {
        PktPlayerState pkt;
        std::memcpy(&pkt, data, sizeof(pkt));
        if (pkt.steamId == m_localSteamId) return;

        auto& rk = m_remoteKnights[pkt.steamId];
        rk.netId = pkt.steamId;
        rk.isLocal = false;
        pkt.name[23] = '\0';
        rk.name = pkt.name;
        rk.wx = pkt.wx;
        rk.wy = pkt.wy;
        rk.wz = pkt.wz;
        rk.facingX = pkt.facingX;
        rk.facingY = pkt.facingY;
        rk.hp = pkt.hp;
        rk.maxHp = pkt.maxHp;
        rk.action = static_cast<game::KnightAction>(pkt.action);

        // If we are host, relay this player state to other clients
        if (m_role == NetRole::HOST && SteamNetworkingSockets()) {
            for (HSteamNetConnection c : m_clientConns) {
                if (c != fromConn) {
                    SteamNetworkingSockets()->SendMessageToConnection(c, &pkt, sizeof(pkt),
                        k_nSteamNetworkingSend_UnreliableNoNagle, nullptr);
                }
            }
        }
    } else if (ptype == PacketType::ATTACK_ENEMY && size == sizeof(PktAttackEnemy)) {
        if (m_role == NetRole::HOST) {
            PktAttackEnemy pkt;
            std::memcpy(&pkt, data, sizeof(pkt));
            m_pendingEnemyHits.push_back({ pkt.attackerSteamId, pkt.enemyId, pkt.rawDamage, pkt.poiseDamage });
        }
    } else if (ptype == PacketType::BONFIRE_REST) {
        if (m_role == NetRole::HOST) {
            m_pendingBonfireRest = true;
        }
    } else if (ptype == PacketType::WORLD_SNAPSHOT && m_role == NetRole::CLIENT) {
        if (size >= 3) {
            uint16_t count = 0;
            std::memcpy(&count, data + 1, sizeof(uint16_t));
            if (size >= 3 + count * sizeof(EnemySnap)) {
                m_latestEnemySnaps.resize(count);
                if (count > 0) {
                    std::memcpy(m_latestEnemySnaps.data(), data + 3, count * sizeof(EnemySnap));
                }
                m_hasNewEnemySnap = true;
            }
        }
    }
}

void SteamNetManager::BroadcastRaw(const void* data, uint32_t size, int sendFlags) {
    ISteamNetworkingSockets* sockets = m_steamInitialized ? SteamNetworkingSockets() : nullptr;
    if (!sockets) return;

    if (m_role == NetRole::HOST) {
        for (HSteamNetConnection c : m_clientConns) {
            sockets->SendMessageToConnection(c, data, size, sendFlags, nullptr);
        }
    } else if (m_role == NetRole::CLIENT && m_hostConn != k_HSteamNetConnection_Invalid) {
        sockets->SendMessageToConnection(m_hostConn, data, size, sendFlags, nullptr);
    }
}

void SteamNetManager::SendLocalPlayerState(const game::Knight& local) {
    if (m_role == NetRole::OFFLINE_SOLO) return;
    PktPlayerState pkt;
    pkt.steamId = m_localSteamId;
    pkt.wx = local.wx;
    pkt.wy = local.wy;
    pkt.wz = local.wz;
    pkt.facingX = local.facingX;
    pkt.facingY = local.facingY;
    pkt.hp = local.hp;
    pkt.maxHp = local.maxHp;
    pkt.action = static_cast<uint8_t>(local.action);
    std::snprintf(pkt.name, sizeof(pkt.name), "%s", m_localName.c_str());
    BroadcastRaw(&pkt, sizeof(pkt), k_nSteamNetworkingSend_UnreliableNoNagle);
}

void SteamNetManager::SendAttackEnemy(uint32_t enemyId, float rawDmg, float poiseDmg) {
    if (m_role != NetRole::CLIENT) return;
    PktAttackEnemy pkt;
    pkt.attackerSteamId = m_localSteamId;
    pkt.enemyId = enemyId;
    pkt.rawDamage = rawDmg;
    pkt.poiseDamage = poiseDmg;
    BroadcastRaw(&pkt, sizeof(pkt), k_nSteamNetworkingSend_Reliable);
}

void SteamNetManager::SendBonfireRest() {
    if (m_role != NetRole::CLIENT) return;
    PktBonfireRest pkt;
    BroadcastRaw(&pkt, sizeof(pkt), k_nSteamNetworkingSend_Reliable);
}

void SteamNetManager::BroadcastWorldSnapshot(const std::vector<game::Enemy>& enemies) {
    if (m_role != NetRole::HOST || m_clientConns.empty()) return;
    uint16_t count = static_cast<uint16_t>(std::min<size_t>(enemies.size(), 64));
    std::vector<uint8_t> buf(3 + count * sizeof(EnemySnap));
    buf[0] = static_cast<uint8_t>(PacketType::WORLD_SNAPSHOT);
    std::memcpy(buf.data() + 1, &count, sizeof(uint16_t));
    for (uint16_t i = 0; i < count; ++i) {
        EnemySnap snap;
        snap.id = enemies[i].id;
        snap.kind = static_cast<uint8_t>(enemies[i].kind);
        snap.action = static_cast<uint8_t>(enemies[i].action);
        snap.parried = enemies[i].parried ? 1 : 0;
        snap.wx = enemies[i].wx;
        snap.wy = enemies[i].wy;
        snap.facingX = enemies[i].facingX;
        snap.facingY = enemies[i].facingY;
        snap.hp = enemies[i].hp;
        snap.maxHp = enemies[i].maxHp;
        std::memcpy(buf.data() + 3 + i * sizeof(EnemySnap), &snap, sizeof(EnemySnap));
    }
    BroadcastRaw(buf.data(), static_cast<uint32_t>(buf.size()), k_nSteamNetworkingSend_UnreliableNoNagle);
}

std::vector<SteamNetManager::IncomingEnemyHit> SteamNetManager::PopPendingEnemyHits() {
    auto out = std::move(m_pendingEnemyHits);
    m_pendingEnemyHits.clear();
    return out;
}

std::vector<EnemySnap> SteamNetManager::PopLatestEnemySnapshots(bool& outHasSnapshot) {
    outHasSnapshot = m_hasNewEnemySnap;
    m_hasNewEnemySnap = false;
    return m_latestEnemySnaps;
}

bool SteamNetManager::PopPendingBonfireRest() {
    bool v = m_pendingBonfireRest;
    m_pendingBonfireRest = false;
    return v;
}

} // namespace net
