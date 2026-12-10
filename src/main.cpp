#include "raylib.h"
#include "iso_math.hpp"
#include "ascii_art.hpp"
#include "combat.hpp"
#include "world.hpp"
#include "steam_net.hpp"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

static void DrawAsciiBar(const Font& font, float x, float y, const char* label,
                         float val, float maxVal, int widthChars, Color fillCol) {
    float ratio = (maxVal > 0.0f) ? iso::Clamp(val / maxVal, 0.0f, 1.0f) : 0.0f;
    int filled = static_cast<int>(std::round(ratio * widthChars));
    std::string bar = std::string(label) + " [";
    for (int i = 0; i < widthChars; ++i) {
        bar += (i < filled) ? '=' : ' ';
    }
    bar += "]";
    char numBuf[32];
    std::snprintf(numBuf, sizeof(numBuf), " %d/%d", static_cast<int>(val), static_cast<int>(maxVal));
    bar += numBuf;
    DrawTextEx(font, bar.c_str(), { x, y }, 16.0f, 0.5f, fillCol);
}

int main() {
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT);
    InitWindow(1280, 720, "ASHEN ASCII // Fake-Isometric Souls-Like + Steam P2P");
    SetTargetFPS(60);

    Font font = GetFontDefault();

    net::SteamNetManager steamNet;
    steamNet.Init();

    game::World world;
    game::InitWorld(world);

    game::Knight localKnight;
    localKnight.isLocal = true;
    localKnight.netId = steamNet.GetLocalSteamId();
    localKnight.name = steamNet.GetLocalName();
    game::ResetKnight(localKnight, 6.5f, 6.5f);

    iso::IsoCamera cam;
    cam.wx = localKnight.wx;
    cam.wy = localKnight.wy;

    bool showLobbyMenu = false;
    std::string codeInput;
    float netSendTimer = 0.0f;
    float snapSendTimer = 0.0f;

    while (!WindowShouldClose()) {
        float dt = std::min(GetFrameTime(), 0.05f);
        int screenW = GetScreenWidth();
        int screenH = GetScreenHeight();
        cam.screenCenterX = screenW * 0.5f;
        cam.screenCenterY = screenH * 0.52f;
        if (cam.shakeTimer > 0.0f) cam.shakeTimer = std::max(0.0f, cam.shakeTimer - dt);

        steamNet.Update();

        // Toggle Lobby Menu
        if (IsKeyPressed(KEY_TAB)) {
            showLobbyMenu = !showLobbyMenu;
        }

        // Handle Lobby Menu text input & hotkeys
        if (showLobbyMenu) {
            int key = GetCharPressed();
            while (key > 0) {
                if (((key >= 'a' && key <= 'z') || (key >= 'A' && key <= 'Z') || (key >= '0' && key <= '9'))
                    && codeInput.size() < 6) {
                    if (key >= 'a' && key <= 'z') key -= 32;
                    codeInput.push_back(static_cast<char>(key));
                }
                key = GetCharPressed();
            }
            if (IsKeyPressed(KEY_BACKSPACE) && !codeInput.empty()) {
                codeInput.pop_back();
            }
            if (IsKeyPressed(KEY_ONE)) {
                steamNet.HostPublicLobby(4);
            }
            if (IsKeyPressed(KEY_TWO) || (IsKeyPressed(KEY_ENTER) && codeInput.size() >= 4)) {
                steamNet.JoinLobbyByCode(codeInput);
            }
            if (IsKeyPressed(KEY_THREE)) {
                steamNet.RefreshPublicLobbies();
            }
            if (IsKeyPressed(KEY_FOUR)) {
                steamNet.LeaveLobby();
            }
        }

        // Gather player input when lobby menu is closed
        game::PlayerInput input{};
        if (!showLobbyMenu) {
            // Screen-space WASD mapped to isometric ground axes:
            // Screen Up    (-wx, -wy)
            // Screen Down  (+wx, +wy)
            // Screen Left  (-wx, +wy)
            // Screen Right (+wx, -wy)
            float sx = 0.0f, sy = 0.0f;
            if (IsKeyDown(KEY_W)) sy -= 1.0f;
            if (IsKeyDown(KEY_S)) sy += 1.0f;
            if (IsKeyDown(KEY_A)) sx -= 1.0f;
            if (IsKeyDown(KEY_D)) sx += 1.0f;
            input.moveX = sx + sy;
            input.moveY = sy - sx;

            // Mouse aim projected onto ground plane
            Vector2 mPos = GetMousePosition();
            Vector2 mWorld = iso::ScreenToWorldGround(mPos.x, mPos.y, cam);
            float adx = mWorld.x - localKnight.wx;
            float ady = mWorld.y - localKnight.wy;
            float alen = std::sqrt(adx * adx + ady * ady);
            if (alen > 0.05f) {
                input.aimX = adx / alen;
                input.aimY = ady / alen;
            } else {
                input.aimX = localKnight.facingX;
                input.aimY = localKnight.facingY;
            }

            bool shiftDown = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
            input.sprint = shiftDown && (sx != 0.0f || sy != 0.0f);
            input.rollPressed = IsKeyPressed(KEY_SPACE);
            input.lightPressed = IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && !shiftDown;
            input.heavyPressed = (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && shiftDown) || IsKeyPressed(KEY_R);
            input.blockHeld = IsMouseButtonDown(MOUSE_BUTTON_RIGHT);
            input.parryPressed = IsKeyPressed(KEY_F);
            input.healPressed = IsKeyPressed(KEY_Q);

            // Bonfire rest
            if (IsKeyPressed(KEY_E) &&
                iso::Dist2D(localKnight.wx, localKnight.wy, world.bonfireX, world.bonfireY) < 2.2f) {
                game::ResetKnight(localKnight, localKnight.wx, localKnight.wy);
                game::SpawnParticles(world.particles, world.bonfireX, world.bonfireY, 0.5f, 16, '*', ascii::COL_BONFIRE_HOT, 3.2f, 0.7f);
                world.texts.push_back({ world.bonfireX, world.bonfireY, 1.8f, "BONFIRE RESTORED", ascii::COL_ESTUS_AMBER, 1.4f });
                if (steamNet.GetRole() == net::NetRole::CLIENT) {
                    steamNet.SendBonfireRest();
                } else {
                    game::ResetEnemies(world);
                }
            }
        }

        // Update local knight
        game::UpdateLocalKnight(localKnight, input, dt, world.particles, world.texts);
        game::ResolveWorldCollision(world, localKnight.wx, localKnight.wy, 0.35f);

        if (localKnight.action == game::KnightAction::DEAD && localKnight.respawnTimer <= 0.0f) {
            game::ResetKnight(localKnight, 6.5f, 6.5f);
        }

        // Check local knight attack hits against enemies
        if (localKnight.IsAttackActive() && !localKnight.hitDeliveredThisSwing) {
            float reach = (localKnight.action == game::KnightAction::HEAVY_ACTIVE) ? 2.15f : 1.75f;
            float dmg = (localKnight.action == game::KnightAction::HEAVY_ACTIVE) ? 46.0f : (24.0f + localKnight.comboStep * 4.0f);
            float poiseDmg = (localKnight.action == game::KnightAction::HEAVY_ACTIVE) ? 35.0f : 16.0f;

            for (auto& e : world.enemies) {
                if (e.action == game::EnemyAction::DEAD) continue;
                float ex = e.wx - localKnight.wx;
                float ey = e.wy - localKnight.wy;
                float dist = std::sqrt(ex * ex + ey * ey);
                if (dist <= reach) {
                    float dot = (dist > 0.001f) ? ((ex / dist) * localKnight.facingX + (ey / dist) * localKnight.facingY) : 1.0f;
                    if (dot > 0.15f || dist < 0.75f) {
                        localKnight.hitDeliveredThisSwing = true;
                        cam.shakeTimer = 0.12f;
                        cam.shakeIntensity = (localKnight.action == game::KnightAction::HEAVY_ACTIVE) ? 5.0f : 2.5f;
                        if (steamNet.GetRole() == net::NetRole::CLIENT) {
                            steamNet.SendAttackEnemy(e.id, dmg, poiseDmg);
                            game::SpawnParticles(world.particles, e.wx, e.wy, 0.6f, 8, '*', ascii::COL_ESTUS_AMBER, 3.0f, 0.35f);
                        } else {
                            game::ApplyHitToEnemy(e, localKnight, dmg, poiseDmg, world.particles, world.texts);
                        }
                    }
                }
            }
        }

        // Host processes remote client hits & bonfire rests
        if (steamNet.GetRole() == net::NetRole::HOST) {
            for (const auto& hit : steamNet.PopPendingEnemyHits()) {
                for (auto& e : world.enemies) {
                    if (e.id == hit.enemyId) {
                        auto& rMap = steamNet.GetRemoteKnights();
                        auto it = rMap.find(hit.attackerId);
                        game::Knight* atk = (it != rMap.end()) ? &it->second : &localKnight;
                        game::ApplyHitToEnemy(e, *atk, hit.rawDamage, hit.poiseDamage, world.particles, world.texts);
                        break;
                    }
                }
            }
            if (steamNet.PopPendingBonfireRest()) {
                game::ResetEnemies(world);
                world.texts.push_back({ world.bonfireX, world.bonfireY, 1.8f, "ALLY RESTED AT BONFIRE", ascii::COL_ESTUS_AMBER, 1.3f });
            }
        }

        // Client applies host enemy snapshots
        if (steamNet.GetRole() == net::NetRole::CLIENT) {
            bool hasSnap = false;
            auto snaps = steamNet.PopLatestEnemySnapshots(hasSnap);
            if (hasSnap) {
                for (const auto& s : snaps) {
                    for (auto& e : world.enemies) {
                        if (e.id == s.id) {
                            e.wx = s.wx;
                            e.wy = s.wy;
                            e.facingX = s.facingX;
                            e.facingY = s.facingY;
                            e.hp = s.hp;
                            e.maxHp = s.maxHp;
                            e.action = static_cast<game::EnemyAction>(s.action);
                            e.parried = (s.parried != 0);
                            break;
                        }
                    }
                }
            }
        }

        // Gather all knights for AI and rendering
        std::vector<game::Knight*> aiKnights = { &localKnight };
        std::vector<const game::Knight*> renderKnights = { &localKnight };
        for (auto& kv : steamNet.GetRemoteKnights()) {
            kv.second.animTimer += dt;
            aiKnights.push_back(&kv.second);
            renderKnights.push_back(&kv.second);
        }

        bool runAI = (steamNet.GetRole() != net::NetRole::CLIENT);
        game::UpdateWorldAIAndParticles(world, aiKnights, dt, runAI);

        // Network state sync (20 Hz)
        netSendTimer += dt;
        if (netSendTimer >= 0.05f) {
            netSendTimer = 0.0f;
            steamNet.SendLocalPlayerState(localKnight);
        }
        snapSendTimer += dt;
        if (snapSendTimer >= 0.05f && steamNet.GetRole() == net::NetRole::HOST) {
            snapSendTimer = 0.0f;
            steamNet.BroadcastWorldSnapshot(world.enemies);
        }

        // Smooth camera follow
        cam.wx += (localKnight.wx - cam.wx) * std::min(1.0f, 8.0f * dt);
        cam.wy += (localKnight.wy - cam.wy) * std::min(1.0f, 8.0f * dt);

        // ==================== RENDER ====================
        BeginDrawing();
        ClearBackground(ascii::COL_BG_VOID);

        game::RenderWorld(world, cam, font, renderKnights);

        // HUD: Top-Left Souls Status
        DrawRectangle(14, 14, 340, 108, Color{ 12, 12, 18, 210 });
        DrawRectangleLines(14, 14, 340, 108, ascii::COL_STONE_LIGHT);
        DrawAsciiBar(font, 24, 24, "HP  ", localKnight.hp, localKnight.maxHp, 18, ascii::COL_BLOOD_RED);
        DrawAsciiBar(font, 24, 46, "STAM", localKnight.stamina, localKnight.maxStamina, 18, ascii::COL_MOSS);
        char estusBuf[64];
        std::snprintf(estusBuf, sizeof(estusBuf), "ESTUS [+]: %d/%d    SOULS: %d",
                      localKnight.estus, localKnight.maxEstus, localKnight.souls);
        DrawTextEx(font, estusBuf, { 24, 72 }, 15.0f, 0.5f, ascii::COL_ESTUS_AMBER);
        DrawTextEx(font, localKnight.IsInvulnerable() ? "STATE: I-FRAME ROLL" :
                           (localKnight.IsParrying() ? "STATE: PARRY WINDOW" : "STATE: COMBAT READY"),
                   { 24, 94 }, 13.0f, 0.5f, ascii::COL_UI_DIM);

        // HUD: Top-Right Steam Lobby / Room Code Badge
        DrawRectangle(screenW - 410, 14, 396, 70, Color{ 12, 12, 18, 210 });
        DrawRectangleLines(screenW - 410, 14, 396, 70, ascii::COL_STONE_LIGHT);
        DrawTextEx(font, steamNet.GetStatusText().c_str(), { static_cast<float>(screenW - 396), 24 }, 15.0f, 0.5f, ascii::COL_KNIGHT_GOLD);
        DrawTextEx(font, "[TAB] Steam Public Lobbies & Room Codes", { static_cast<float>(screenW - 396), 50 }, 13.0f, 0.5f, ascii::COL_UI_TEXT);

        // HUD: Bottom Controls
        const char* controls = "WASD: Move | SPACE: Roll (i-frames) | LMB: Light R1 | Shift+LMB / R: Heavy R2 | RMB: Block | F: Parry | Q: Estus | E: Bonfire";
        Vector2 csz = MeasureTextEx(font, controls, 13.0f, 0.5f);
        DrawRectangle(static_cast<int>(screenW * 0.5f - csz.x * 0.5f - 12), screenH - 34,
                      static_cast<int>(csz.x + 24), 24, Color{ 12, 12, 18, 200 });
        DrawTextEx(font, controls, { screenW * 0.5f - csz.x * 0.5f, static_cast<float>(screenH - 28) }, 13.0f, 0.5f, ascii::COL_UI_DIM);

        // Lobby Overlay Modal
        if (showLobbyMenu) {
            int mw = 620, mh = 430;
            int mx = (screenW - mw) / 2;
            int my = (screenH - mh) / 2;
            DrawRectangle(mx, my, mw, mh, Color{ 14, 15, 22, 242 });
            DrawRectangleLines(mx, my, mw, mh, ascii::COL_KNIGHT_GOLD);

            DrawTextEx(font, "=== STEAM PUBLIC LOBBIES (P2P) ===", { static_cast<float>(mx + 24), static_cast<float>(my + 20) }, 18.0f, 0.5f, ascii::COL_KNIGHT_GOLD);
            DrawTextEx(font, steamNet.GetStatusText().c_str(), { static_cast<float>(mx + 24), static_cast<float>(my + 48) }, 15.0f, 0.5f, ascii::COL_UI_TEXT);

            DrawTextEx(font, "[1] Host Public Lobby (Generates Shareable Room Code)", { static_cast<float>(mx + 24), static_cast<float>(my + 84) }, 15.0f, 0.5f, ascii::COL_KNIGHT_STEEL);

            std::string codeLine = "[2] Join by Room Code: [ " + codeInput + std::string(6 - codeInput.size(), '_') + " ]  (Type code + ENTER or 2)";
            DrawTextEx(font, codeLine.c_str(), { static_cast<float>(mx + 24), static_cast<float>(my + 114) }, 15.0f, 0.5f, ascii::COL_IFRAME_CYAN);

            DrawTextEx(font, "[3] Refresh Public Lobby List    [4] Leave Lobby / Solo    [TAB] Close", { static_cast<float>(mx + 24), static_cast<float>(my + 144) }, 14.0f, 0.5f, ascii::COL_UI_DIM);

            DrawRectangleLines(mx + 24, my + 174, mw - 48, 226, ascii::COL_STONE_LIGHT);
            DrawTextEx(font, "PUBLIC LOBBIES (Click to Join):", { static_cast<float>(mx + 34), static_cast<float>(my + 182) }, 14.0f, 0.5f, ascii::COL_ESTUS_AMBER);

            const auto& lobbies = steamNet.GetPublicLobbies();
            if (lobbies.empty()) {
                DrawTextEx(font, "  No public lobbies loaded. Press [3] to refresh or [1] to host.", { static_cast<float>(mx + 34), static_cast<float>(my + 212) }, 14.0f, 0.5f, ascii::COL_UI_DIM);
            } else {
                Vector2 mp = GetMousePosition();
                for (size_t i = 0; i < lobbies.size() && i < 7; ++i) {
                    float rowY = static_cast<float>(my + 210 + i * 26);
                    Rectangle rowRect = { static_cast<float>(mx + 32), rowY, static_cast<float>(mw - 64), 22.0f };
                    bool hover = CheckCollisionPointRec(mp, rowRect);
                    if (hover) {
                        DrawRectangleRec(rowRect, Color{ 45, 50, 68, 220 });
                        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
                            steamNet.JoinLobbyDirect(lobbies[i].lobbyId);
                        }
                    }
                    char rowBuf[128];
                    std::snprintf(rowBuf, sizeof(rowBuf), "CODE: %-6s | Host: %-18s | Players: %d/%d",
                                  lobbies[i].roomCode.c_str(), lobbies[i].hostName.c_str(),
                                  lobbies[i].memberCount, lobbies[i].maxMembers);
                    DrawTextEx(font, rowBuf, { static_cast<float>(mx + 40), rowY + 3 }, 14.0f, 0.5f, hover ? ascii::COL_KNIGHT_GOLD : ascii::COL_UI_TEXT);
                }
            }
        }

        EndDrawing();
    }

    steamNet.Shutdown();
    CloseWindow();
    return 0;
}
