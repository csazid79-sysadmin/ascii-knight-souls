#include "world.hpp"
#include "ascii_art.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>

namespace game {

void ResetEnemies(World& w) {
    w.enemies.clear();
    auto addEnemy = [&](uint32_t id, EnemyKind kind, float x, float y) {
        Enemy e;
        e.id = id;
        e.kind = kind;
        e.spawnX = x;
        e.spawnY = y;
        e.wx = x;
        e.wy = y;
        e.maxHp = (kind == EnemyKind::ABYSSAL_BOSS) ? 320.0f : 90.0f;
        e.hp = e.maxHp;
        e.maxPoise = (kind == EnemyKind::ABYSSAL_BOSS) ? 65.0f : 28.0f;
        e.poise = e.maxPoise;
        e.action = EnemyAction::IDLE;
        w.enemies.push_back(e);
    };

    addEnemy(1, EnemyKind::HOLLOW_SOLDIER, 11.5f, 6.5f);
    addEnemy(2, EnemyKind::HOLLOW_SOLDIER, 6.5f, 12.5f);
    addEnemy(3, EnemyKind::HOLLOW_SOLDIER, 14.5f, 12.5f);
    addEnemy(4, EnemyKind::ABYSSAL_BOSS,   18.5f, 18.5f);
}

void InitWorld(World& w) {
    for (int y = 0; y < MAP_H; ++y) {
        for (int x = 0; x < MAP_W; ++x) {
            if (x <= 1 || y <= 1 || x >= MAP_W - 2 || y >= MAP_H - 2) {
                w.tiles[y][x] = TileKind::VOID_ABYSS;
            } else if ((x == 9 && y == 9) || (x == 9 && y == 14) ||
                       (x == 14 && y == 9) || (x == 14 && y == 14) ||
                       (x == 16 && y == 6) || (x == 6 && y == 16)) {
                w.tiles[y][x] = TileKind::PILLAR;
            } else if ((x * 7 + y * 13) % 9 == 0) {
                w.tiles[y][x] = TileKind::MOSS_STONE;
            } else if ((x * 5 + y * 3) % 7 == 0) {
                w.tiles[y][x] = TileKind::CRACKED_SLAB;
            } else {
                w.tiles[y][x] = TileKind::STONE_FLOOR;
            }
        }
    }
    w.tiles[5][5] = TileKind::BONFIRE;
    w.bonfireX = 5.5f;
    w.bonfireY = 5.5f;
    ResetEnemies(w);
}

bool IsWalkable(const World& w, float wx, float wy) {
    int tx = static_cast<int>(std::floor(wx));
    int ty = static_cast<int>(std::floor(wy));
    if (tx < 0 || ty < 0 || tx >= MAP_W || ty >= MAP_H) return false;
    TileKind t = w.tiles[ty][tx];
    return t != TileKind::VOID_ABYSS && t != TileKind::PILLAR;
}

void ResolveWorldCollision(const World& w, float& wx, float& wy, float radius) {
    // Keep within walkable bounds
    wx = iso::Clamp(wx, 2.2f, static_cast<float>(MAP_W - 2) - 0.2f);
    wy = iso::Clamp(wy, 2.2f, static_cast<float>(MAP_H - 2) - 0.2f);

    // Push out of pillar tiles
    int cx = static_cast<int>(std::floor(wx));
    int cy = static_cast<int>(std::floor(wy));
    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            int tx = cx + dx;
            int ty = cy + dy;
            if (tx < 0 || ty < 0 || tx >= MAP_W || ty >= MAP_H) continue;
            if (w.tiles[ty][tx] == TileKind::PILLAR || w.tiles[ty][tx] == TileKind::VOID_ABYSS) {
                float closestX = iso::Clamp(wx, static_cast<float>(tx), static_cast<float>(tx + 1));
                float closestY = iso::Clamp(wy, static_cast<float>(ty), static_cast<float>(ty + 1));
                float distX = wx - closestX;
                float distY = wy - closestY;
                float d2 = distX * distX + distY * distY;
                if (d2 < radius * radius && d2 > 0.00001f) {
                    float d = std::sqrt(d2);
                    wx = closestX + (distX / d) * radius;
                    wy = closestY + (distY / d) * radius;
                }
            }
        }
    }
}

void UpdateWorldAIAndParticles(World& w, std::vector<Knight*>& allKnights, float dt, bool runAI) {
    w.timeAccum += dt;

    // Ambient bonfire embers
    if (std::rand() % 6 == 0) {
        SpawnParticles(w.particles, w.bonfireX, w.bonfireY, 0.3f, 1, '^', ascii::COL_BONFIRE_HOT, 0.9f, 0.65f);
    }

    // Update particles
    for (auto it = w.particles.begin(); it != w.particles.end();) {
        it->life -= dt;
        if (it->life <= 0.0f) {
            it = w.particles.erase(it);
        } else {
            it->wx += it->vx * dt;
            it->wy += it->vy * dt;
            it->wz += it->vz * dt;
            it->vz -= 6.5f * dt;
            if (it->wz < 0.0f) { it->wz = 0.0f; it->vz *= -0.3f; }
            ++it;
        }
    }

    // Update floating combat text
    for (auto it = w.texts.begin(); it != w.texts.end();) {
        it->life -= dt;
        if (it->life <= 0.0f) {
            it = w.texts.erase(it);
        } else {
            it->wz += 0.9f * dt;
            ++it;
        }
    }

    if (!runAI) return;

    // Update enemy AI
    for (auto& e : w.enemies) {
        if (e.flashTimer > 0.0f) e.flashTimer = std::max(0.0f, e.flashTimer - dt);

        if (e.action == EnemyAction::DEAD) {
            e.respawnTimer -= dt;
            if (e.respawnTimer <= 0.0f) {
                e.wx = e.spawnX;
                e.wy = e.spawnY;
                e.hp = e.maxHp;
                e.poise = e.maxPoise;
                e.parried = false;
                e.action = EnemyAction::IDLE;
            }
            continue;
        }

        // Find nearest alive knight
        Knight* nearest = nullptr;
        float bestDist = 9999.0f;
        for (Knight* k : allKnights) {
            if (!k || k->action == KnightAction::DEAD) continue;
            float d = iso::Dist2D(e.wx, e.wy, k->wx, k->wy);
            if (d < bestDist) {
                bestDist = d;
                nearest = k;
            }
        }

        e.actionTimer += dt;
        float aggroRange = (e.kind == EnemyKind::ABYSSAL_BOSS) ? 9.5f : 7.0f;
        float atkRange   = (e.kind == EnemyKind::ABYSSAL_BOSS) ? 2.1f : 1.55f;
        float moveSpeed  = (e.kind == EnemyKind::ABYSSAL_BOSS) ? 3.1f : 2.5f;

        switch (e.action) {
            case EnemyAction::IDLE: {
                if (nearest && bestDist < aggroRange) {
                    e.action = EnemyAction::CHASE;
                }
                break;
            }
            case EnemyAction::CHASE: {
                if (!nearest || bestDist > aggroRange * 1.4f) {
                    e.action = EnemyAction::IDLE;
                    break;
                }
                float dx = nearest->wx - e.wx;
                float dy = nearest->wy - e.wy;
                float len = std::max(0.001f, std::sqrt(dx * dx + dy * dy));
                e.facingX = dx / len;
                e.facingY = dy / len;
                if (bestDist <= atkRange) {
                    e.action = EnemyAction::WINDUP;
                    e.actionTimer = 0.0f;
                    e.actionDuration = (e.kind == EnemyKind::ABYSSAL_BOSS) ? 0.58f : 0.48f;
                    e.hitDelivered = false;
                } else {
                    e.wx += e.facingX * moveSpeed * dt;
                    e.wy += e.facingY * moveSpeed * dt;
                    ResolveWorldCollision(w, e.wx, e.wy, 0.35f);
                }
                break;
            }
            case EnemyAction::WINDUP: {
                if (nearest) {
                    float dx = nearest->wx - e.wx;
                    float dy = nearest->wy - e.wy;
                    float len = std::max(0.001f, std::sqrt(dx * dx + dy * dy));
                    e.facingX = dx / len;
                    e.facingY = dy / len;
                }
                if (e.actionTimer >= e.actionDuration) {
                    e.action = EnemyAction::ACTIVE;
                    e.actionTimer = 0.0f;
                    e.actionDuration = 0.16f;
                    e.hitDelivered = false;
                }
                break;
            }
            case EnemyAction::ACTIVE: {
                if (!e.hitDelivered) {
                    e.hitDelivered = true;
                    float dmg = (e.kind == EnemyKind::ABYSSAL_BOSS) ? 38.0f : 22.0f;
                    float poiseDmg = (e.kind == EnemyKind::ABYSSAL_BOSS) ? 28.0f : 16.0f;
                    for (Knight* k : allKnights) {
                        if (!k || k->action == KnightAction::DEAD) continue;
                        if (iso::Dist2D(e.wx, e.wy, k->wx, k->wy) <= atkRange + 0.45f) {
                            bool dodged = false, parried = false, blocked = false;
                            ApplyHitToKnight(*k, e.wx, e.wy, dmg, poiseDmg, dodged, parried, blocked, w.particles, w.texts);
                            if (parried) {
                                e.parried = true;
                                e.action = EnemyAction::STAGGER;
                                e.actionTimer = 0.0f;
                                e.actionDuration = 2.2f; // Long riposte window!
                                break;
                            }
                        }
                    }
                }
                if (e.action == EnemyAction::ACTIVE && e.actionTimer >= e.actionDuration) {
                    e.action = EnemyAction::RECOVERY;
                    e.actionTimer = 0.0f;
                    e.actionDuration = (e.kind == EnemyKind::ABYSSAL_BOSS) ? 0.65f : 0.55f;
                }
                break;
            }
            case EnemyAction::RECOVERY:
            case EnemyAction::STAGGER: {
                if (e.actionTimer >= e.actionDuration) {
                    e.parried = false;
                    e.action = EnemyAction::CHASE;
                    e.actionTimer = 0.0f;
                }
                break;
            }
            case EnemyAction::DEAD:
                break;
        }
    }
}

namespace {
struct RenderItem {
    float sortKey = 0.0f;
    std::function<void()> draw;
};
} // namespace

void RenderWorld(const World& w, const iso::IsoCamera& cam, const Font& font,
                 const std::vector<const Knight*>& allKnights) {
    // 1. Ground Pass (Painter's back-to-front by tx + ty)
    for (int sum = 0; sum <= (MAP_W - 1) + (MAP_H - 1); ++sum) {
        for (int tx = 0; tx < MAP_W; ++tx) {
            int ty = sum - tx;
            if (ty < 0 || ty >= MAP_H) continue;
            TileKind t = w.tiles[ty][tx];
            if (t == TileKind::VOID_ABYSS) continue;

            Vector2 center = iso::WorldToScreen(static_cast<float>(tx) + 0.5f,
                                                static_cast<float>(ty) + 0.5f, 0.0f, cam);

            const char* glyph = ".";
            Color col = ascii::COL_STONE_DARK;
            if (t == TileKind::MOSS_STONE) {
                glyph = ",,";
                col = ascii::COL_MOSS;
            } else if (t == TileKind::CRACKED_SLAB) {
                glyph = "::";
                col = ascii::COL_STONE_MID;
            } else if (t == TileKind::BONFIRE) {
                glyph = "==";
                col = ascii::COL_BONFIRE_HOT;
            } else if (t == TileKind::PILLAR) {
                glyph = "##";
                col = ascii::COL_STONE_LIGHT;
            } else {
                glyph = ((tx + ty) % 2 == 0) ? "." : "+";
                col = ((tx + ty) % 2 == 0) ? ascii::COL_STONE_DARK : ascii::COL_STONE_MID;
            }

            // Draw subtle isometric diamond outline using ASCII corner dots
            ascii::DrawAsciiCentered(font, glyph, center.x, center.y, 15.0f, col);
        }
    }

    // 2. Ground Shadows Pass (always under vertical entities)
    for (const Knight* k : allKnights) {
        if (!k || k->action == KnightAction::DEAD) continue;
        Vector2 sh = iso::WorldToScreen(k->wx, k->wy, 0.0f, cam);
        ascii::DrawAsciiCentered(font, "(___)", sh.x, sh.y + 2.0f, 12.0f, Color{ 0, 0, 0, 140 });
    }
    for (const auto& e : w.enemies) {
        if (e.action == EnemyAction::DEAD) continue;
        Vector2 sh = iso::WorldToScreen(e.wx, e.wy, 0.0f, cam);
        ascii::DrawAsciiCentered(font, "(===)", sh.x, sh.y + 2.0f, 12.0f, Color{ 0, 0, 0, 140 });
    }

    // 3. Collect Vertical Drawables for Painter's Algorithm (NO DEPTH BUFFER!)
    std::vector<RenderItem> items;
    items.reserve(128);

    // Pillars
    for (int ty = 0; ty < MAP_H; ++ty) {
        for (int tx = 0; tx < MAP_W; ++tx) {
            if (w.tiles[ty][tx] != TileKind::PILLAR) continue;
            float px = static_cast<float>(tx) + 0.5f;
            float py = static_cast<float>(ty) + 0.5f;
            RenderItem item;
            item.sortKey = iso::PainterSortKey(px, py, 0.0f, 1);
            item.draw = [&, px, py]() {
                Vector2 foot = iso::WorldToScreen(px, py, 0.0f, cam);
                static const std::vector<std::string> pillar = {
                    " [===] ",
                    " |###| ",
                    " |###| ",
                    " |###| ",
                    " [___] "
                };
                ascii::DrawAsciiSprite(font, pillar, foot.x, foot.y, 15.0f, ascii::COL_STONE_LIGHT, false);
            };
            items.push_back(std::move(item));
        }
    }

    // Bonfire
    {
        RenderItem item;
        item.sortKey = iso::PainterSortKey(w.bonfireX, w.bonfireY, 0.0f, 1);
        int frame = static_cast<int>(w.timeAccum * 5.0f);
        item.draw = [&, frame]() {
            Vector2 foot = iso::WorldToScreen(w.bonfireX, w.bonfireY, 0.0f, cam);
            ascii::DrawAsciiSprite(font, ascii::GetBonfireSprite(frame), foot.x, foot.y, 16.0f, ascii::COL_BONFIRE_HOT, false);
            ascii::DrawAsciiCentered(font, "[E] BONFIRE", foot.x, foot.y - 68.0f, 12.0f, ascii::COL_ESTUS_AMBER);
        };
        items.push_back(std::move(item));
    }

    // Enemies
    for (const auto& e : w.enemies) {
        if (e.action == EnemyAction::DEAD) continue;
        const Enemy* ep = &e;
        RenderItem item;
        item.sortKey = iso::PainterSortKey(ep->wx, ep->wy, ep->wz, 2);
        item.draw = [&, ep]() {
            const Enemy& e = *ep;
            Vector2 foot = iso::WorldToScreen(e.wx, e.wy, e.wz, cam);
            bool flip = (e.facingX - e.facingY) < 0.0f;
            bool windup = (e.action == EnemyAction::WINDUP);
            bool atk = (e.action == EnemyAction::ACTIVE);
            bool stag = (e.action == EnemyAction::STAGGER);

            Color col = (e.kind == EnemyKind::ABYSSAL_BOSS) ? ascii::COL_BOSS_ABYSS : ascii::COL_HOLLOW_BONE;
            if (e.flashTimer > 0.0f) col = WHITE;
            else if (e.parried) col = ascii::COL_PARRY_FLASH;
            else if (windup) col = ascii::COL_BLOOD_RED;

            const auto& sprite = (e.kind == EnemyKind::ABYSSAL_BOSS)
                ? ascii::GetAbyssalBoss(windup, atk, stag)
                : ascii::GetHollowSoldier(windup, atk);

            float fSize = (e.kind == EnemyKind::ABYSSAL_BOSS) ? 17.0f : 15.0f;
            ascii::DrawAsciiSprite(font, sprite, foot.x, foot.y, fSize, col, flip);

            // Overhead ASCII HP bar
            int bars = static_cast<int>(std::ceil((e.hp / e.maxHp) * 8.0f));
            std::string hpBar = "[";
            for (int b = 0; b < 8; ++b) hpBar += (b < bars) ? '#' : '-';
            hpBar += "]";
            float barY = foot.y - ((e.kind == EnemyKind::ABYSSAL_BOSS) ? 84.0f : 64.0f);
            ascii::DrawAsciiCentered(font, hpBar.c_str(), foot.x, barY, 11.0f, ascii::COL_BLOOD_RED);
            if (e.parried) {
                ascii::DrawAsciiCentered(font, "RIPOSTE!", foot.x, barY - 13.0f, 12.0f, ascii::COL_PARRY_FLASH);
            }
        };
        items.push_back(std::move(item));
    }

    // Knights (local + remote players)
    for (const Knight* k : allKnights) {
        if (!k) continue;
        RenderItem item;
        item.sortKey = iso::PainterSortKey(k->wx, k->wy, k->wz, 2);
        item.draw = [&, k]() {
            Vector2 foot = iso::WorldToScreen(k->wx, k->wy, k->wz, cam);
            if (k->action == KnightAction::DEAD) {
                ascii::DrawAsciiCentered(font, "x_X", foot.x, foot.y - 6.0f, 15.0f, ascii::COL_BLOOD_RED);
                return;
            }

            bool flip = (k->facingX - k->facingY) < 0.0f;
            int frame = static_cast<int>(k->animTimer * 7.0f);

            Color col = k->isLocal ? ascii::COL_KNIGHT_STEEL : ascii::COL_KNIGHT_ALLY;
            if (k->flashTimer > 0.0f) col = ascii::COL_BLOOD_RED;
            else if (k->IsInvulnerable()) col = ascii::COL_IFRAME_CYAN;
            else if (k->IsParrying()) col = ascii::COL_PARRY_FLASH;
            else if (k->action == KnightAction::HEAL) col = ascii::COL_ESTUS_AMBER;

            const std::vector<std::string>* sprite = &ascii::GetKnightIdle(frame);
            switch (k->action) {
                case KnightAction::MOVE:           sprite = &ascii::GetKnightWalk(frame); break;
                case KnightAction::ROLL:           sprite = &ascii::GetKnightRoll(frame); break;
                case KnightAction::BLOCK:          sprite = &ascii::GetKnightBlock(); break;
                case KnightAction::PARRY_ACTIVE:
                case KnightAction::PARRY_RECOVERY: sprite = &ascii::GetKnightParry(); break;
                case KnightAction::LIGHT_WINDUP:
                case KnightAction::HEAVY_WINDUP:   sprite = &ascii::GetKnightAttackWindup(); break;
                case KnightAction::LIGHT_ACTIVE:
                case KnightAction::LIGHT_RECOVERY: sprite = &ascii::GetKnightAttackActive(); break;
                case KnightAction::HEAVY_ACTIVE:
                case KnightAction::HEAVY_RECOVERY: sprite = &ascii::GetKnightHeavyActive(); break;
                case KnightAction::HEAL:           sprite = &ascii::GetKnightHeal(); break;
                case KnightAction::STAGGER:        sprite = &ascii::GetKnightStagger(); break;
                default: break;
            }

            ascii::DrawAsciiSprite(font, *sprite, foot.x, foot.y, 16.0f, col, flip);

            // Slash arc effect during active frames
            if (k->IsAttackActive()) {
                Vector2 arcPos = iso::WorldToScreen(k->wx + k->facingX * 1.0f,
                                                    k->wy + k->facingY * 1.0f, k->wz + 0.5f, cam);
                const char* slash = (k->action == KnightAction::HEAVY_ACTIVE) ? "==*//" : "-=*";
                Color slashCol = (k->action == KnightAction::HEAVY_ACTIVE) ? ascii::COL_KNIGHT_GOLD : WHITE;
                ascii::DrawAsciiCentered(font, slash, arcPos.x, arcPos.y, 18.0f, slashCol);
            }

            // Nameplate for remote allies
            if (!k->isLocal) {
                ascii::DrawAsciiCentered(font, k->name.c_str(), foot.x, foot.y - 68.0f, 12.0f, ascii::COL_KNIGHT_ALLY);
            }
        };
        items.push_back(std::move(item));
    }

    // Particles
    for (const auto& p : w.particles) {
        const AsciiParticle* pp = &p;
        RenderItem item;
        item.sortKey = iso::PainterSortKey(pp->wx, pp->wy, pp->wz, 3);
        item.draw = [&, pp]() {
            const AsciiParticle& p = *pp;
            Vector2 pos = iso::WorldToScreen(p.wx, p.wy, p.wz, cam);
            char s[2] = { p.glyph, '\0' };
            Color c = p.color;
            c.a = static_cast<unsigned char>(255.0f * iso::Clamp(p.life / p.maxLife, 0.0f, 1.0f));
            ascii::DrawAsciiCentered(font, s, pos.x, pos.y, 14.0f, c);
        };
        items.push_back(std::move(item));
    }

    // Sort back-to-front (Painter's Algorithm — zero depth buffer)
    std::sort(items.begin(), items.end(), [](const RenderItem& a, const RenderItem& b) {
        return a.sortKey < b.sortKey;
    });

    for (auto& item : items) {
        item.draw();
    }

    // 4. Floating Combat Text (drawn on top of world)
    for (const auto& ft : w.texts) {
        Vector2 pos = iso::WorldToScreen(ft.wx, ft.wy, ft.wz, cam);
        Color c = ft.color;
        c.a = static_cast<unsigned char>(255.0f * iso::Clamp(ft.life, 0.0f, 1.0f));
        ascii::DrawAsciiCentered(font, ft.text.c_str(), pos.x, pos.y, 13.0f, c);
    }
}

} // namespace game
