#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include <unordered_map>
#include "steam/steam_api.h"
#include "steam/isteammatchmaking.h"
#include "steam/isteamnetworkingsockets.h"
#include "steam/isteamnetworkingutils.h"
#include "combat.hpp"

namespace net {

enum class NetRole : uint8_t {
    OFFLINE_SOLO = 0,
    HOST,
    CLIENT
};

enum class PacketType : uint8_t {
    PLAYER_STATE = 1,
    ATTACK_ENEMY = 2,
    WORLD_SNAPSHOT = 3,
    BONFIRE_REST = 4
};

#pragma pack(push, 1)
struct PktPlayerState {
    uint8_t type = static_cast<uint8_t>(PacketType::PLAYER_STATE);
    uint64_t steamId = 0;
    float wx = 0.0f;
    float wy = 0.0f;
    float wz = 0.0f;
    float facingX = 1.0f;
    float facingY = 0.0f;
    float hp = 120.0f;
    float maxHp = 120.0f;
    uint8_t action = 0;
    char name[24]{};
};

struct PktAttackEnemy {
    uint8_t type = static_cast<uint8_t>(PacketType::ATTACK_ENEMY);
    uint64_t attackerSteamId = 0;
    uint32_t enemyId = 0;
    float rawDamage = 0.0f;
    float poiseDamage = 0.0f;
};

struct EnemySnap {
    uint32_t id = 0;
    uint8_t kind = 0;
    uint8_t action = 0;
    uint8_t parried = 0;
    float wx = 0.0f;
    float wy = 0.0f;
    float facingX = 1.0f;
    float facingY = 0.0f;
    float hp = 0.0f;
    float maxHp = 0.0f;
};

struct PktBonfireRest {
    uint8_t type = static_cast<uint8_t>(PacketType::BONFIRE_REST);
};
#pragma pack(pop)

struct PublicLobbyInfo {
    CSteamID lobbyId;
    std::string roomCode;
    std::string hostName;
    int memberCount = 0;
    int maxMembers = 4;
};

class SteamNetManager {
public:
    SteamNetManager() = default;
    ~SteamNetManager();

    bool Init();
    void Shutdown();
    void Update();

    bool IsSteamReady() const { return m_steamInitialized; }
    NetRole GetRole() const { return m_role; }
    const std::string& GetStatusText() const { return m_statusText; }
    const std::string& GetRoomCode() const { return m_roomCode; }
    uint64_t GetLocalSteamId() const { return m_localSteamId; }
    const std::string& GetLocalName() const { return m_localName; }

    // Lobby actions
    void HostPublicLobby(int maxPlayers = 4);
    void JoinLobbyByCode(const std::string& code);
    void RefreshPublicLobbies();
    void JoinLobbyDirect(CSteamID lobbyId);
    void LeaveLobby();

    const std::vector<PublicLobbyInfo>& GetPublicLobbies() const { return m_publicLobbies; }

    // Gameplay networking
    void SendLocalPlayerState(const game::Knight& local);
    void SendAttackEnemy(uint32_t enemyId, float rawDmg, float poiseDmg);
    void SendBonfireRest();
    void BroadcastWorldSnapshot(const std::vector<game::Enemy>& enemies);

    // Access remote knights & incoming events
    std::unordered_map<uint64_t, game::Knight>& GetRemoteKnights() { return m_remoteKnights; }
    const std::unordered_map<uint64_t, game::Knight>& GetRemoteKnights() const { return m_remoteKnights; }

    struct IncomingEnemyHit {
        uint64_t attackerId = 0;
        uint32_t enemyId = 0;
        float rawDamage = 0.0f;
        float poiseDamage = 0.0f;
    };
    std::vector<IncomingEnemyHit> PopPendingEnemyHits();
    std::vector<EnemySnap> PopLatestEnemySnapshots(bool& outHasSnapshot);
    bool PopPendingBonfireRest();

private:
    static std::string GenerateRoomCode();
    void OpenHostListenSocket();
    void ConnectToHost(CSteamID hostId);
    void CloseNetworkSockets();
    void HandlePacket(const uint8_t* data, uint32_t size, HSteamNetConnection fromConn);
    void BroadcastRaw(const void* data, uint32_t size, int sendFlags);

    // Steam CallResults
    CCallResult<SteamNetManager, LobbyCreated_t> m_callLobbyCreated;
    CCallResult<SteamNetManager, LobbyMatchList_t> m_callLobbyList;
    CCallResult<SteamNetManager, LobbyEnter_t> m_callLobbyEnter;

    void OnLobbyCreated(LobbyCreated_t* pCallback, bool bIOFailure);
    void OnLobbyMatchList(LobbyMatchList_t* pCallback, bool bIOFailure);
    void OnLobbyEnter(LobbyEnter_t* pCallback, bool bIOFailure);

    STEAM_CALLBACK(SteamNetManager, OnNetConnectionStatusChanged, SteamNetConnectionStatusChangedCallback_t);

    bool m_steamInitialized = false;
    NetRole m_role = NetRole::OFFLINE_SOLO;
    uint64_t m_localSteamId = 0;
    std::string m_localName = "Ashen Knight";
    std::string m_statusText = "Offline (Solo)";
    std::string m_roomCode;

    CSteamID m_currentLobby;
    bool m_searchingByCode = false;
    std::string m_targetCode;
    std::vector<PublicLobbyInfo> m_publicLobbies;

    HSteamListenSocket m_listenSocket = k_HSteamListenSocket_Invalid;
    HSteamNetPollGroup m_pollGroup = k_HSteamNetPollGroup_Invalid;
    HSteamNetConnection m_hostConn = k_HSteamNetConnection_Invalid;
    std::vector<HSteamNetConnection> m_clientConns;

    std::unordered_map<uint64_t, game::Knight> m_remoteKnights;
    std::vector<IncomingEnemyHit> m_pendingEnemyHits;
    std::vector<EnemySnap> m_latestEnemySnaps;
    bool m_hasNewEnemySnap = false;
    bool m_pendingBonfireRest = false;
};

} // namespace net
