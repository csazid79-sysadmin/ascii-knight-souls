#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "raylib.h"

namespace game {

enum class KnightAction : uint8_t {
    IDLE = 0,
    MOVE,
    ROLL,
    LIGHT_WINDUP,
    LIGHT_ACTIVE,
    LIGHT_RECOVERY,
    HEAVY_WINDUP,
    HEAVY_ACTIVE,
    HEAVY_RECOVERY,
    BLOCK,
    PARRY_ACTIVE,
    PARRY_RECOVERY,
    HEAL,
    STAGGER,
    DEAD
};

enum class EnemyKind : uint8_t {
    HOLLOW_SOLDIER = 0,
    ABYSSAL_BOSS   = 1
};

enum class EnemyAction : uint8_t {
    IDLE = 0,
    CHASE,
    WINDUP,
    ACTIVE,
    RECOVERY,
    STAGGER,
    DEAD
};

struct Knight {
    uint64_t netId = 0; // SteamID64 or 0 for local solo
    std::string name = "Ashen Knight";
    bool isLocal = false;

    float wx = 0.0f;
    float wy = 0.0f;
    float wz = 0.0f;
    float vx = 0.0f;
    float vy = 0.0f;
    float vz = 0.0f;

    float facingX = 1.0f;
    float facingY = 0.0f;

    float hp = 120.0f;
    float maxHp = 120.0f;
    float stamina = 100.0f;
    float maxStamina = 100.0f;
    float staminaRegenDelay = 0.0f;
    float poise = 40.0f;
    float maxPoise = 40.0f;

    int estus = 4;
    int maxEstus = 4;
    int souls = 0;

    KnightAction action = KnightAction::IDLE;
    float actionTimer = 0.0f;
    float actionDuration = 0.0f;
    float rollDirX = 1.0f;
    float rollDirY = 0.0f;
    int comboStep = 0;
    bool bufferedLight = false;
    bool hitDeliveredThisSwing = false;

    float animTimer = 0.0f;
    float flashTimer = 0.0f;
    float respawnTimer = 0.0f;

    bool IsInvulnerable() const {
        if (action == KnightAction::ROLL) {
            // I-frames during the core of the dodge roll
            return actionTimer >= 0.04f && actionTimer <= 0.30f;
        }
        return false;
    }

    bool IsBlocking() const {
        return action == KnightAction::BLOCK;
    }

    bool IsParrying() const {
        return action == KnightAction::PARRY_ACTIVE;
    }

    bool IsAttackActive() const {
        return action == KnightAction::LIGHT_ACTIVE || action == KnightAction::HEAVY_ACTIVE;
    }

    bool CanAct() const {
        return action == KnightAction::IDLE || action == KnightAction::MOVE || action == KnightAction::BLOCK;
    }
};

struct Enemy {
    uint32_t id = 0;
    EnemyKind kind = EnemyKind::HOLLOW_SOLDIER;
    float spawnX = 0.0f;
    float spawnY = 0.0f;
    float wx = 0.0f;
    float wy = 0.0f;
    float wz = 0.0f;
    float facingX = -1.0f;
    float facingY = 0.0f;

    float hp = 90.0f;
    float maxHp = 90.0f;
    float poise = 30.0f;
    float maxPoise = 30.0f;

    EnemyAction action = EnemyAction::IDLE;
    float actionTimer = 0.0f;
    float actionDuration = 0.0f;
    bool hitDelivered = false;
    bool parried = false; // Vulnerable to riposte!
    float flashTimer = 0.0f;
    float respawnTimer = 0.0f;
};

struct AsciiParticle {
    float wx = 0.0f;
    float wy = 0.0f;
    float wz = 0.0f;
    float vx = 0.0f;
    float vy = 0.0f;
    float vz = 0.0f;
    char glyph = '*';
    Color color = WHITE;
    float life = 0.5f;
    float maxLife = 0.5f;
};

struct FloatingText {
    float wx = 0.0f;
    float wy = 0.0f;
    float wz = 1.0f;
    std::string text;
    Color color = WHITE;
    float life = 1.0f;
};

struct PlayerInput {
    float moveX = 0.0f;
    float moveY = 0.0f;
    float aimX = 1.0f;
    float aimY = 0.0f;
    bool sprint = false;
    bool rollPressed = false;
    bool lightPressed = false;
    bool heavyPressed = false;
    bool blockHeld = false;
    bool parryPressed = false;
    bool healPressed = false;
};

void ResetKnight(Knight& k, float spawnX, float spawnY);
void UpdateLocalKnight(Knight& k, const PlayerInput& in, float dt,
                       std::vector<AsciiParticle>& particles,
                       std::vector<FloatingText>& texts);

// Returns damage dealt (0 if blocked/dodged/parried), and sets outParried/outBlocked flags
float ApplyHitToKnight(Knight& target, float attackerX, float attackerY,
                       float rawDamage, float poiseDamage,
                       bool& outDodged, bool& outParried, bool& outBlocked,
                       std::vector<AsciiParticle>& particles,
                       std::vector<FloatingText>& texts);

void ApplyHitToEnemy(Enemy& e, Knight& attacker, float rawDamage, float poiseDamage,
                     std::vector<AsciiParticle>& particles,
                     std::vector<FloatingText>& texts);

void SpawnParticles(std::vector<AsciiParticle>& particles, float wx, float wy, float wz,
                    int count, char glyph, Color col, float speed = 2.5f, float life = 0.45f);

} // namespace game
