#include "steam_net.hpp"
#include <algorithm>
#include <cctype>
#include <cstdlib>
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

    // Use ManualDispatch + flat C API so MinGW-w64 and MSVC share the exact same ABI
    SteamAPI_ManualDispatch_Init();
    m_steamPipe = SteamAPI_GetHSteamPipe();
    m_steamInitialized = true;

    ISteamUser* user = SteamAPI_SteamUser();
    ISteamFriends* friends = SteamAPI_SteamFriends();
    ISteamNetworkingUtils* netUtils = SteamAPI_SteamNetworkingUtils_SteamAPI();

    m_localSteamId = user ? SteamAPI_ISteamUser_GetSteamID(user) : 0;
    const char* persona = friends ? SteamAPI_ISteamFriends_GetPersonaName(friends) : nullptr;
    m_localName = (persona && persona[0]) ? persona : "Ashen Knight";

    if (netUtils) {
        SteamAPI_ISteamNetworkingUtils_InitRelayNetworkAccess(netUtils);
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
    ISteamMatchmaking* mm = SteamAPI_SteamMatchmaking();
    if (!mm) return;

    LeaveLobby();
    m_roomCode = GenerateRoomCode();
    m_statusText = "Creating public lobby...";
    m_pendingLobbyCreate = SteamAPI_ISteamMatchmaking_CreateLobby(mm, k_ELobbyTypePublic, maxPlayers);
}

void SteamNetManager::JoinLobbyByCode(const std::string& code) {
    if (!m_steamInitialized) {
        m_statusText = "Cannot join: Steam not running";
        return;
    }
    ISteamMatchmaking* mm = SteamAPI_SteamMatchmaking();
    if (!mm) return;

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

    SteamAPI_ISteamMatchmaking_AddRequestLobbyListStringFilter(mm, "game", GAME_TAG, k_ELobbyComparisonEqual);
    SteamAPI_ISteamMatchmaking_AddRequestLobbyListStringFilter(mm, "room_code", upper.c_str(), k_ELobbyComparisonEqual);
    SteamAPI_ISteamMatchmaking_AddRequestLobbyListResultCountFilter(mm, 10);
    m_pendingLobbyList = SteamAPI_ISteamMatchmaking_RequestLobbyList(mm);
}

void SteamNetManager::RefreshPublicLobbies() {
    if (!m_steamInitialized) {
        m_statusText = "Steam not running";
        return;
    }
    ISteamMatchmaking* mm = SteamAPI_SteamMatchmaking();
    if (!mm) return;

    m_searchingByCode = false;
    m_statusText = "Refreshing public lobbies...";
    SteamAPI_ISteamMatchmaking_AddRequestLobbyListStringFilter(mm, "game", GAME_TAG, k_ELobbyComparisonEqual);
    SteamAPI_ISteamMatchmaking_AddRequestLobbyListResultCountFilter(mm, 20);
    m_pendingLobbyList = SteamAPI_ISteamMatchmaking_RequestLobbyList(mm);
}

void SteamNetManager::JoinLobbyDirect(uint64_t lobbyId) {
    if (!m_steamInitialized || lobbyId == 0) return;
    ISteamMatchmaking* mm = SteamAPI_SteamMatchmaking();
    if (!mm) return;

    LeaveLobby();
    m_statusText = "Joining lobby...";
    m_pendingLobbyEnter = SteamAPI_ISteamMatchmaking_JoinLobby(mm, lobbyId);
}

void SteamNetManager::LeaveLobby() {
    CloseNetworkSockets();
    ISteamMatchmaking* mm = m_steamInitialized ? SteamAPI_SteamMatchmaking() : nullptr;
    if (mm && m_currentLobby != 0) {
        SteamAPI_ISteamMatchmaking_LeaveLobby(mm, m_currentLobby);
    }
    m_currentLobby = 0;
    m_roomCode.clear();
    m_remoteKnights.clear();
    m_role = NetRole::OFFLINE_SOLO;
    if (m_steamInitialized) {
        m_statusText = "Steam Ready (Solo)";
    }
}

void SteamNetManager::OnLobbyCreated(const LobbyCreated_t* pCallback, bool bIOFailure) {
    if (bIOFailure || !pCallback || pCallback->m_eResult != k_EResultOK) {
        m_statusText = "Failed to create lobby";
        m_role = NetRole::OFFLINE_SOLO;
        return;
    }

    ISteamMatchmaking* mm = SteamAPI_SteamMatchmaking();
    m_currentLobby = pCallback->m_ulSteamIDLobby;
    if (mm) {
        SteamAPI_ISteamMatchmaking_SetLobbyData(mm, m_currentLobby, "game", GAME_TAG);
        SteamAPI_ISteamMatchmaking_SetLobbyData(mm, m_currentLobby, "room_code", m_roomCode.c_str());
        SteamAPI_ISteamMatchmaking_SetLobbyData(mm, m_currentLobby, "host_name", m_localName.c_str());
    }

    m_role = NetRole::HOST;
    OpenHostListenSocket();
    m_statusText = "Hosting Public Lobby | CODE: " + m_roomCode;
}

void SteamNetManager::OnLobbyMatchList(const LobbyMatchList_t* pCallback, bool bIOFailure) {
    m_publicLobbies.clear();
    if (bIOFailure || !pCallback) {
        m_statusText = "Lobby search failed";
        return;
    }

    ISteamMatchmaking* mm = SteamAPI_SteamMatchmaking();
    if (!mm) return;

    uint32 count = pCallback->m_nLobbiesMatching;
    for (uint32 i = 0; i < count; ++i) {
        uint64_t id = SteamAPI_ISteamMatchmaking_GetLobbyByIndex(mm, static_cast<int>(i));
        PublicLobbyInfo info;
        info.lobbyId = id;
        const char* code = SteamAPI_ISteamMatchmaking_GetLobbyData(mm, id, "room_code");
        const char* host = SteamAPI_ISteamMatchmaking_GetLobbyData(mm, id, "host_name");
        info.roomCode = code ? code : "";
        info.hostName = (host && host[0]) ? host : "Knight";
        info.memberCount = SteamAPI_ISteamMatchmaking_GetNumLobbyMembers(mm, id);
        info.maxMembers = SteamAPI_ISteamMatchmaking_GetLobbyMemberLimit(mm, id);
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

void SteamNetManager::OnLobbyEnter(const LobbyEnter_t* pCallback, bool bIOFailure) {
    if (bIOFailure || !pCallback || pCallback->m_EChatRoomEnterResponse != k_EChatRoomEnterResponseSuccess) {
        m_statusText = "Failed to enter lobby";
        m_role = NetRole::OFFLINE_SOLO;
        return;
    }

    ISteamMatchmaking* mm = SteamAPI_SteamMatchmaking();
    m_currentLobby = pCallback->m_ulSteamIDLobby;
    const char* code = mm ? SteamAPI_ISteamMatchmaking_GetLobbyData(mm, m_currentLobby, "room_code") : nullptr;
    m_roomCode = code ? code : "??????";

    uint64_t owner = mm ? SteamAPI_ISteamMatchmaking_GetLobbyOwner(mm, m_currentLobby) : 0;
    if (owner == m_localSteamId) {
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
    ISteamNetworkingSockets* sockets = SteamAPI_SteamNetworkingSockets_SteamAPI();
    if (!sockets) return;
    m_listenSocket = SteamAPI_ISteamNetworkingSockets_CreateListenSocketP2P(sockets, 0, 0, nullptr);
    m_pollGroup = SteamAPI_ISteamNetworkingSockets_CreatePollGroup(sockets);
}

void SteamNetManager::ConnectToHost(uint64_t hostId) {
    CloseNetworkSockets();
    ISteamNetworkingSockets* sockets = SteamAPI_SteamNetworkingSockets_SteamAPI();
    if (!sockets) return;
    SteamNetworkingIdentity identity{};
    identity.SetSteamID64(hostId);
    m_hostConn = SteamAPI_ISteamNetworkingSockets_ConnectP2P(sockets, identity, 0, 0, nullptr);
}

void SteamNetManager::CloseNetworkSockets() {
    ISteamNetworkingSockets* sockets = m_steamInitialized ? SteamAPI_SteamNetworkingSockets_SteamAPI() : nullptr;
    if (sockets) {
        for (HSteamNetConnection c : m_clientConns) {
            SteamAPI_ISteamNetworkingSockets_CloseConnection(sockets, c, 0, "Closing", false);
        }
        if (m_hostConn != k_HSteamNetConnection_Invalid) {
            SteamAPI_ISteamNetworkingSockets_CloseConnection(sockets, m_hostConn, 0, "Leaving", false);
        }
        if (m_pollGroup != k_HSteamNetPollGroup_Invalid) {
            SteamAPI_ISteamNetworkingSockets_DestroyPollGroup(sockets, m_pollGroup);
        }
        if (m_listenSocket != k_HSteamListenSocket_Invalid) {
            SteamAPI_ISteamNetworkingSockets_CloseListenSocket(sockets, m_listenSocket);
        }
    }
    m_clientConns.clear();
    m_hostConn = k_HSteamNetConnection_Invalid;
    m_pollGroup = k_HSteamNetPollGroup_Invalid;
    m_listenSocket = k_HSteamListenSocket_Invalid;
}

void SteamNetManager::OnNetConnectionStatusChanged(const SteamNetConnectionStatusChangedCallback_t* pInfo) {
    ISteamNetworkingSockets* sockets = SteamAPI_SteamNetworkingSockets_SteamAPI();
    if (!sockets || !pInfo) return;

    if (m_role == NetRole::HOST) {
        if (pInfo->m_info.m_hListenSocket == m_listenSocket &&
            pInfo->m_info.m_eState == k_ESteamNetworkingConnectionState_Connecting) {
            if (SteamAPI_ISteamNetworkingSockets_AcceptConnection(sockets, pInfo->m_hConn) == k_EResultOK) {
                SteamAPI_ISteamNetworkingSockets_SetConnectionPollGroup(sockets, pInfo->m_hConn, m_pollGroup);
                m_clientConns.push_back(pInfo->m_hConn);
            } else {
                SteamAPI_ISteamNetworkingSockets_CloseConnection(sockets, pInfo->m_hConn, 0, nullptr, false);
            }
        } else if (pInfo->m_info.m_eState == k_ESteamNetworkingConnectionState_ClosedByPeer ||
                   pInfo->m_info.m_eState == k_ESteamNetworkingConnectionState_ProblemDetectedLocally) {
            uint64_t peerId = pInfo->m_info.m_identityRemote.GetSteamID64();
            m_remoteKnights.erase(peerId);
            m_clientConns.erase(std::remove(m_clientConns.begin(), m_clientConns.end(), pInfo->m_hConn), m_clientConns.end());
            SteamAPI_ISteamNetworkingSockets_CloseConnection(sockets, pInfo->m_hConn, 0, nullptr, false);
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

void SteamNetManager::ProcessManualCallbacks() {
    SteamAPI_ManualDispatch_RunFrame(m_steamPipe);
    CallbackMsg_t callback{};
    while (SteamAPI_ManualDispatch_GetNextCallback(m_steamPipe, &callback)) {
        if (callback.m_iCallback == SteamAPICallCompleted_t::k_iCallback) {
            const auto* pCallCompleted = reinterpret_cast<const SteamAPICallCompleted_t*>(callback.m_pubParam);
            if (pCallCompleted->m_hAsyncCall == m_pendingLobbyCreate &&
                pCallCompleted->m_iCallback == LobbyCreated_t::k_iCallback) {
                LobbyCreated_t res{};
                bool bFailed = false;
                if (SteamAPI_ManualDispatch_GetAPICallResult(m_steamPipe, pCallCompleted->m_hAsyncCall,
                        &res, sizeof(res), LobbyCreated_t::k_iCallback, &bFailed)) {
                    OnLobbyCreated(&res, bFailed);
                }
                m_pendingLobbyCreate = k_uAPICallInvalid;
            } else if (pCallCompleted->m_hAsyncCall == m_pendingLobbyList &&
                       pCallCompleted->m_iCallback == LobbyMatchList_t::k_iCallback) {
                LobbyMatchList_t res{};
                bool bFailed = false;
                if (SteamAPI_ManualDispatch_GetAPICallResult(m_steamPipe, pCallCompleted->m_hAsyncCall,
                        &res, sizeof(res), LobbyMatchList_t::k_iCallback, &bFailed)) {
                    OnLobbyMatchList(&res, bFailed);
                }
                m_pendingLobbyList = k_uAPICallInvalid;
            } else if (pCallCompleted->m_hAsyncCall == m_pendingLobbyEnter &&
                       pCallCompleted->m_iCallback == LobbyEnter_t::k_iCallback) {
                LobbyEnter_t res{};
                bool bFailed = false;
                if (SteamAPI_ManualDispatch_GetAPICallResult(m_steamPipe, pCallCompleted->m_hAsyncCall,
                        &res, sizeof(res), LobbyEnter_t::k_iCallback, &bFailed)) {
                    OnLobbyEnter(&res, bFailed);
                }
                m_pendingLobbyEnter = k_uAPICallInvalid;
            }
        } else if (callback.m_iCallback == SteamNetConnectionStatusChangedCallback_t::k_iCallback) {
            const auto* pInfo = reinterpret_cast<const SteamNetConnectionStatusChangedCallback_t*>(callback.m_pubParam);
            OnNetConnectionStatusChanged(pInfo);
        }
        SteamAPI_ManualDispatch_FreeLastCallback(m_steamPipe);
    }
}

void SteamNetManager::Update() {
    if (!m_steamInitialized) return;
    ProcessManualCallbacks();

    ISteamNetworkingSockets* sockets = SteamAPI_SteamNetworkingSockets_SteamAPI();
    if (!sockets) return;

    SteamNetworkingMessage_t* msgs[32];
    if (m_role == NetRole::HOST && m_pollGroup != k_HSteamNetPollGroup_Invalid) {
        int n = SteamAPI_ISteamNetworkingSockets_ReceiveMessagesOnPollGroup(sockets, m_pollGroup, msgs, 32);
        for (int i = 0; i < n; ++i) {
            HandlePacket(static_cast<const uint8_t*>(msgs[i]->m_pData), msgs[i]->m_cbSize, msgs[i]->m_conn);
            msgs[i]->Release();
        }
    } else if (m_role == NetRole::CLIENT && m_hostConn != k_HSteamNetConnection_Invalid) {
        int n = SteamAPI_ISteamNetworkingSockets_ReceiveMessagesOnConnection(sockets, m_hostConn, msgs, 32);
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

        ISteamNetworkingSockets* sockets = SteamAPI_SteamNetworkingSockets_SteamAPI();
        if (m_role == NetRole::HOST && sockets) {
            for (HSteamNetConnection c : m_clientConns) {
                if (c != fromConn) {
                    SteamAPI_ISteamNetworkingSockets_SendMessageToConnection(
                        sockets, c, &pkt, sizeof(pkt), k_nSteamNetworkingSend_UnreliableNoNagle, nullptr);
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
    ISteamNetworkingSockets* sockets = m_steamInitialized ? SteamAPI_SteamNetworkingSockets_SteamAPI() : nullptr;
    if (!sockets) return;

    if (m_role == NetRole::HOST) {
        for (HSteamNetConnection c : m_clientConns) {
            SteamAPI_ISteamNetworkingSockets_SendMessageToConnection(sockets, c, data, size, sendFlags, nullptr);
        }
    } else if (m_role == NetRole::CLIENT && m_hostConn != k_HSteamNetConnection_Invalid) {
        SteamAPI_ISteamNetworkingSockets_SendMessageToConnection(sockets, m_hostConn, data, size, sendFlags, nullptr);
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
