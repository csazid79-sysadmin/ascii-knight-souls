#pragma once
#include <vector>
#include "raylib.h"
#include "iso_math.hpp"
#include "combat.hpp"

namespace game {

constexpr int MAP_W = 24;
constexpr int MAP_H = 24;

enum class TileKind : uint8_t {
    VOID_ABYSS = 0,
    STONE_FLOOR,
    MOSS_STONE,
    CRACKED_SLAB,
    PILLAR,
    BONFIRE
};

struct World {
    TileKind tiles[MAP_H][MAP_W]{};
    float bonfireX = 5.5f;
    float bonfireY = 5.5f;

    std::vector<Enemy> enemies;
    std::vector<AsciiParticle> particles;
    std::vector<FloatingText> texts;

    float timeAccum = 0.0f;
};

void InitWorld(World& w);
void ResetEnemies(World& w);
bool IsWalkable(const World& w, float wx, float wy);
void ResolveWorldCollision(const World& w, float& wx, float& wy, float radius = 0.35f);

void UpdateWorldAIAndParticles(World& w, std::vector<Knight*>& allKnights, float dt, bool runAI);

// Renders the entire fake-isometric ASCII scene using Painter's Algorithm (no depth buffer)
void RenderWorld(const World& w, const iso::IsoCamera& cam, const Font& font,
                 const std::vector<const Knight*>& allKnights);

} // namespace game
