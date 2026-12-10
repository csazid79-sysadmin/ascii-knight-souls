#include "combat.hpp"
#include "iso_math.hpp"
#include "ascii_art.hpp"
#include <cmath>
#include <cstdlib>
#include <cstdio>

namespace game {

static float RandRange(float lo, float hi) {
    float t = static_cast<float>(std::rand()) / static_cast<float>(RAND_MAX);
    return lo + t * (hi - lo);
}

void SpawnParticles(std::vector<AsciiParticle>& particles, float wx, float wy, float wz,
                    int count, char glyph, Color col, float speed, float life) {
    for (int i = 0; i < count; ++i) {
        AsciiParticle p;
        p.wx = wx + RandRange(-0.15f, 0.15f);
        p.wy = wy + RandRange(-0.15f, 0.15f);
        p.wz = wz + RandRange(0.1f, 0.6f);
        float ang = RandRange(0.0f, 6.28318f);
        float spd = RandRange(speed * 0.35f, speed);
        p.vx = std::cos(ang) * spd;
        p.vy = std::sin(ang) * spd;
        p.vz = RandRange(1.2f, 3.6f);
        p.glyph = glyph;
        p.color = col;
        p.life = RandRange(life * 0.65f, life * 1.15f);
        p.maxLife = p.life;
        particles.push_back(p);
    }
}

void ResetKnight(Knight& k, float spawnX, float spawnY) {
    k.wx = spawnX;
    k.wy = spawnY;
    k.wz = 0.0f;
    k.vx = 0.0f;
    k.vy = 0.0f;
    k.vz = 0.0f;
    k.hp = k.maxHp;
    k.stamina = k.maxStamina;
    k.poise = k.maxPoise;
    k.estus = k.maxEstus;
    k.action = KnightAction::IDLE;
    k.actionTimer = 0.0f;
    k.actionDuration = 0.0f;
    k.comboStep = 0;
    k.bufferedLight = false;
    k.hitDeliveredThisSwing = false;
    k.flashTimer = 0.0f;
}

static bool SpendStamina(Knight& k, float cost) {
    if (k.stamina <= 1.0f) return false;
    k.stamina = std::max(0.0f, k.stamina - cost);
    k.staminaRegenDelay = (k.stamina <= 0.1f) ? 1.15f : 0.65f;
    return true;
}

static void StartLightAttack(Knight& k, const PlayerInput& in) {
    if (!SpendStamina(k, 16.0f)) return;
    k.facingX = in.aimX;
    k.facingY = in.aimY;
    k.action = KnightAction::LIGHT_WINDUP;
    k.actionTimer = 0.0f;
    k.actionDuration = 0.14f;
    k.hitDeliveredThisSwing = false;
    k.bufferedLight = false;
}

static void StartHeavyAttack(Knight& k, const PlayerInput& in) {
    if (!SpendStamina(k, 28.0f)) return;
    k.facingX = in.aimX;
    k.facingY = in.aimY;
    k.action = KnightAction::HEAVY_WINDUP;
    k.actionTimer = 0.0f;
    k.actionDuration = 0.34f;
    k.hitDeliveredThisSwing = false;
    k.comboStep = 0;
}

void UpdateLocalKnight(Knight& k, const PlayerInput& in, float dt,
                       std::vector<AsciiParticle>& particles,
                       std::vector<FloatingText>& texts) {
    k.animTimer += dt;
    if (k.flashTimer > 0.0f) k.flashTimer = std::max(0.0f, k.flashTimer - dt);

    if (k.action == KnightAction::DEAD) {
        k.respawnTimer -= dt;
        return;
    }

    // Stamina regeneration (slower while blocking)
    if (k.staminaRegenDelay > 0.0f) {
        k.staminaRegenDelay -= dt;
    } else if (k.action == KnightAction::IDLE || k.action == KnightAction::MOVE || k.action == KnightAction::BLOCK) {
        float regenRate = (k.action == KnightAction::BLOCK) ? 10.0f : 34.0f;
        k.stamina = std::min(k.maxStamina, k.stamina + regenRate * dt);
    }

    // Poise recovery when not staggered
    if (k.action != KnightAction::STAGGER) {
        k.poise = std::min(k.maxPoise, k.poise + 12.0f * dt);
    }

    // Action state machine
    k.actionTimer += dt;

    switch (k.action) {
        case KnightAction::IDLE:
        case KnightAction::MOVE:
        case KnightAction::BLOCK: {
            // Priority: Parry > Roll > Heal > Heavy > Light > Block > Move
            if (in.parryPressed && SpendStamina(k, 14.0f)) {
                k.facingX = in.aimX;
                k.facingY = in.aimY;
                k.action = KnightAction::PARRY_ACTIVE;
                k.actionTimer = 0.0f;
                k.actionDuration = 0.20f;
                break;
            }
            if (in.rollPressed && SpendStamina(k, 22.0f)) {
                float dx = in.moveX;
                float dy = in.moveY;
                float len = std::sqrt(dx * dx + dy * dy);
                if (len > 0.05f) {
                    k.rollDirX = dx / len;
                    k.rollDirY = dy / len;
                } else {
                    k.rollDirX = in.aimX;
                    k.rollDirY = in.aimY;
                }
                k.facingX = k.rollDirX;
                k.facingY = k.rollDirY;
                k.action = KnightAction::ROLL;
                k.actionTimer = 0.0f;
                k.actionDuration = 0.38f;
                k.vz = 1.6f; // slight hop arc in fake isometric z
                SpawnParticles(particles, k.wx, k.wy, 0.1f, 4, '.', ascii::COL_ASH, 1.4f, 0.3f);
                break;
            }
            if (in.healPressed && k.estus > 0 && k.hp < k.maxHp) {
                k.estus--;
                k.action = KnightAction::HEAL;
                k.actionTimer = 0.0f;
                k.actionDuration = 0.55f;
                k.hp = std::min(k.maxHp, k.hp + 52.0f);
                SpawnParticles(particles, k.wx, k.wy, 0.4f, 10, '+', ascii::COL_ESTUS_AMBER, 1.8f, 0.7f);
                texts.push_back({ k.wx, k.wy, 1.4f, "+52 ESTUS", ascii::COL_ESTUS_AMBER, 0.9f });
                break;
            }
            if (in.heavyPressed) {
                StartHeavyAttack(k, in);
                break;
            }
            if (in.lightPressed) {
                k.comboStep = 0;
                StartLightAttack(k, in);
                break;
            }

            // Movement & Blocking
            float moveLen = std::sqrt(in.moveX * in.moveX + in.moveY * in.moveY);
            if (in.blockHeld) {
                k.action = KnightAction::BLOCK;
                k.facingX = in.aimX;
                k.facingY = in.aimY;
                float spd = 2.4f;
                if (moveLen > 0.05f) {
                    k.vx = (in.moveX / moveLen) * spd;
                    k.vy = (in.moveY / moveLen) * spd;
                } else {
                    k.vx = k.vy = 0.0f;
                }
            } else if (moveLen > 0.05f) {
                k.action = KnightAction::MOVE;
                float spd = 4.6f;
                if (in.sprint && k.stamina > 2.0f) {
                    spd = 6.9f;
                    k.stamina = std::max(0.0f, k.stamina - 18.0f * dt);
                    k.staminaRegenDelay = 0.45f;
                }
                k.vx = (in.moveX / moveLen) * spd;
                k.vy = (in.moveY / moveLen) * spd;
                k.facingX = in.moveX / moveLen;
                k.facingY = in.moveY / moveLen;
            } else {
                k.action = KnightAction::IDLE;
                k.vx = k.vy = 0.0f;
            }
            break;
        }

        case KnightAction::ROLL: {
            float speed = 9.2f * (1.0f - 0.35f * (k.actionTimer / k.actionDuration));
            k.vx = k.rollDirX * speed;
            k.vy = k.rollDirY * speed;
            if (k.actionTimer >= k.actionDuration) {
                k.action = KnightAction::IDLE;
                k.vx = k.vy = 0.0f;
            }
            break;
        }

        case KnightAction::LIGHT_WINDUP: {
            k.vx = k.facingX * 1.4f;
            k.vy = k.facingY * 1.4f;
            if (k.actionTimer >= k.actionDuration) {
                k.action = KnightAction::LIGHT_ACTIVE;
                k.actionTimer = 0.0f;
                k.actionDuration = 0.14f;
                k.hitDeliveredThisSwing = false;
            }
            break;
        }

        case KnightAction::LIGHT_ACTIVE: {
            k.vx = k.facingX * 3.0f;
            k.vy = k.facingY * 3.0f;
            if (in.lightPressed && k.comboStep < 2) {
                k.bufferedLight = true;
            }
            if (k.actionTimer >= k.actionDuration) {
                k.action = KnightAction::LIGHT_RECOVERY;
                k.actionTimer = 0.0f;
                k.actionDuration = 0.20f;
            }
            break;
        }

        case KnightAction::LIGHT_RECOVERY: {
            k.vx *= 0.80f;
            k.vy *= 0.80f;
            if (in.lightPressed && k.comboStep < 2) {
                k.bufferedLight = true;
            }
            if (k.actionTimer >= k.actionDuration) {
                if (k.bufferedLight && k.comboStep < 2) {
                    k.comboStep++;
                    StartLightAttack(k, in);
                } else {
                    k.comboStep = 0;
                    k.action = KnightAction::IDLE;
                }
            }
            break;
        }

        case KnightAction::HEAVY_WINDUP: {
            k.vx = k.facingX * 0.8f;
            k.vy = k.facingY * 0.8f;
            if (k.actionTimer >= k.actionDuration) {
                k.action = KnightAction::HEAVY_ACTIVE;
                k.actionTimer = 0.0f;
                k.actionDuration = 0.18f;
                k.hitDeliveredThisSwing = false;
                SpawnParticles(particles, k.wx + k.facingX * 0.9f, k.wy + k.facingY * 0.9f, 0.5f,
                               6, '*', ascii::COL_KNIGHT_GOLD, 3.0f, 0.35f);
            }
            break;
        }

        case KnightAction::HEAVY_ACTIVE: {
            k.vx = k.facingX * 4.2f;
            k.vy = k.facingY * 4.2f;
            if (k.actionTimer >= k.actionDuration) {
                k.action = KnightAction::HEAVY_RECOVERY;
                k.actionTimer = 0.0f;
                k.actionDuration = 0.34f;
            }
            break;
        }

        case KnightAction::HEAVY_RECOVERY:
        case KnightAction::PARRY_RECOVERY:
        case KnightAction::HEAL:
        case KnightAction::STAGGER: {
            k.vx *= 0.82f;
            k.vy *= 0.82f;
            if (k.actionTimer >= k.actionDuration) {
                k.action = KnightAction::IDLE;
                k.vx = k.vy = 0.0f;
            }
            break;
        }

        case KnightAction::PARRY_ACTIVE: {
            k.vx = k.vy = 0.0f;
            if (k.actionTimer >= k.actionDuration) {
                k.action = KnightAction::PARRY_RECOVERY;
                k.actionTimer = 0.0f;
                k.actionDuration = 0.24f;
            }
            break;
        }

        case KnightAction::DEAD:
            break;
    }

    // Apply horizontal velocity & fake-isometric vertical gravity
    k.wx += k.vx * dt;
    k.wy += k.vy * dt;
    if (k.wz > 0.0f || k.vz != 0.0f) {
        k.wz += k.vz * dt;
        k.vz -= 12.0f * dt;
        if (k.wz <= 0.0f) {
            k.wz = 0.0f;
            k.vz = 0.0f;
        }
    }
}

float ApplyHitToKnight(Knight& target, float attackerX, float attackerY,
                       float rawDamage, float poiseDamage,
                       bool& outDodged, bool& outParried, bool& outBlocked,
                       std::vector<AsciiParticle>& particles,
                       std::vector<FloatingText>& texts) {
    outDodged = false;
    outParried = false;
    outBlocked = false;
    if (target.action == KnightAction::DEAD) return 0.0f;

    // 1. Check I-frames
    if (target.IsInvulnerable()) {
        outDodged = true;
        texts.push_back({ target.wx, target.wy, 1.4f, "DODGE", ascii::COL_IFRAME_CYAN, 0.55f });
        return 0.0f;
    }

    // 2. Check Parry window
    if (target.IsParrying()) {
        outParried = true;
        target.flashTimer = 0.25f;
        SpawnParticles(particles, target.wx, target.wy, 0.7f, 14, '*', ascii::COL_PARRY_FLASH, 4.2f, 0.45f);
        texts.push_back({ target.wx, target.wy, 1.6f, "PARRY!", ascii::COL_PARRY_FLASH, 1.0f });
        return 0.0f;
    }

    // 3. Check Shield Block (must roughly face attacker)
    float toAttX = attackerX - target.wx;
    float toAttY = attackerY - target.wy;
    float len = std::sqrt(toAttX * toAttX + toAttY * toAttY);
    if (len > 0.001f) { toAttX /= len; toAttY /= len; }
    float facingDot = toAttX * target.facingX + toAttY * target.facingY;

    if (target.IsBlocking() && facingDot > -0.15f) {
        float stamCost = rawDamage * 0.9f;
        if (target.stamina >= stamCost) {
            outBlocked = true;
            target.stamina -= stamCost;
            target.staminaRegenDelay = 0.7f;
            float chipDmg = rawDamage * 0.15f;
            target.hp = std::max(0.0f, target.hp - chipDmg);
            SpawnParticles(particles, target.wx + target.facingX * 0.4f, target.wy + target.facingY * 0.4f,
                           0.6f, 8, '#', ascii::COL_KNIGHT_STEEL, 3.0f, 0.3f);
            char buf[32];
            std::snprintf(buf, sizeof(buf), "BLOCK -%d", static_cast<int>(chipDmg));
            texts.push_back({ target.wx, target.wy, 1.4f, buf, ascii::COL_KNIGHT_STEEL, 0.65f });
            if (target.hp <= 0.0f) {
                target.action = KnightAction::DEAD;
                target.respawnTimer = 3.5f;
            }
            return chipDmg;
        } else {
            // Guard break!
            target.stamina = 0.0f;
            target.staminaRegenDelay = 1.4f;
            target.action = KnightAction::STAGGER;
            target.actionTimer = 0.0f;
            target.actionDuration = 0.85f;
            texts.push_back({ target.wx, target.wy, 1.6f, "GUARD BREAK!", ascii::COL_BLOOD_RED, 1.0f });
        }
    }

    // 4. Direct hit
    target.hp = std::max(0.0f, target.hp - rawDamage);
    target.poise -= poiseDamage;
    target.flashTimer = 0.20f;

    // Knockback
    target.wx -= toAttX * 0.45f;
    target.wy -= toAttY * 0.45f;

    SpawnParticles(particles, target.wx, target.wy, 0.6f, 10, ';', ascii::COL_BLOOD_RED, 3.2f, 0.45f);
    char buf[32];
    std::snprintf(buf, sizeof(buf), "-%d", static_cast<int>(rawDamage));
    texts.push_back({ target.wx, target.wy, 1.4f, buf, ascii::COL_BLOOD_RED, 0.8f });

    if (target.hp <= 0.0f) {
        target.action = KnightAction::DEAD;
        target.respawnTimer = 3.5f;
        target.souls = target.souls / 2;
        texts.push_back({ target.wx, target.wy, 2.0f, "YOU DIED", ascii::COL_BLOOD_RED, 2.5f });
    } else if (target.poise <= 0.0f) {
        target.poise = target.maxPoise;
        target.action = KnightAction::STAGGER;
        target.actionTimer = 0.0f;
        target.actionDuration = 0.45f;
    }

    return rawDamage;
}

void ApplyHitToEnemy(Enemy& e, Knight& attacker, float rawDamage, float poiseDamage,
                     std::vector<AsciiParticle>& particles,
                     std::vector<FloatingText>& texts) {
    if (e.action == EnemyAction::DEAD) return;

    float mult = 1.0f;
    bool isRiposte = false;
    if (e.parried) {
        mult = 2.5f;
        isRiposte = true;
        e.parried = false;
    }

    float dmg = rawDamage * mult;
    e.hp = std::max(0.0f, e.hp - dmg);
    e.poise -= poiseDamage;
    e.flashTimer = 0.18f;

    // Knockback away from attacker
    float dx = e.wx - attacker.wx;
    float dy = e.wy - attacker.wy;
    float len = std::sqrt(dx * dx + dy * dy);
    if (len > 0.001f) {
        e.wx += (dx / len) * (isRiposte ? 0.85f : 0.35f);
        e.wy += (dy / len) * (isRiposte ? 0.85f : 0.35f);
    }

    SpawnParticles(particles, e.wx, e.wy, 0.6f, isRiposte ? 18 : 9,
                   isRiposte ? '*' : ';',
                   isRiposte ? ascii::COL_PARRY_FLASH : ascii::COL_BLOOD_RED,
                   isRiposte ? 4.5f : 3.0f, 0.5f);

    char buf[48];
    if (isRiposte) {
        std::snprintf(buf, sizeof(buf), "RIPOSTE -%d!", static_cast<int>(dmg));
        texts.push_back({ e.wx, e.wy, 1.7f, buf, ascii::COL_PARRY_FLASH, 1.1f });
    } else {
        std::snprintf(buf, sizeof(buf), "-%d", static_cast<int>(dmg));
        texts.push_back({ e.wx, e.wy, 1.4f, buf, ascii::COL_ESTUS_AMBER, 0.75f });
    }

    if (e.hp <= 0.0f) {
        e.action = EnemyAction::DEAD;
        e.respawnTimer = (e.kind == EnemyKind::ABYSSAL_BOSS) ? 20.0f : 12.0f;
        int soulReward = (e.kind == EnemyKind::ABYSSAL_BOSS) ? 500 : 120;
        attacker.souls += soulReward;
        std::snprintf(buf, sizeof(buf), "+%d SOULS", soulReward);
        texts.push_back({ e.wx, e.wy, 2.0f, buf, ascii::COL_KNIGHT_GOLD, 1.3f });
    } else if (e.poise <= 0.0f) {
        e.poise = e.maxPoise;
        e.action = EnemyAction::STAGGER;
        e.actionTimer = 0.0f;
        e.actionDuration = 0.55f;
    }
}

} // namespace game
