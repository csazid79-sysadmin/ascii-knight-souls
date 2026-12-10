#pragma once
#include <cmath>
#include <algorithm>
#include "raylib.h"

namespace iso {

// Tile dimensions in screen pixels for the ASCII fake-isometric grid
constexpr float TILE_HALF_W = 22.0f;
constexpr float TILE_HALF_H = 11.0f;
constexpr float HEIGHT_SCALE = 14.0f;

struct Vec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

struct IsoCamera {
    float wx = 0.0f;
    float wy = 0.0f;
    float screenCenterX = 640.0f;
    float screenCenterY = 360.0f;
    float shakeTimer = 0.0f;
    float shakeIntensity = 0.0f;
};

// Projects 3D world coordinates (wx, wy, wz) into 2D screen space without a depth buffer.
inline Vector2 WorldToScreen(float wx, float wy, float wz, const IsoCamera& cam) {
    float rx = wx - cam.wx;
    float ry = wy - cam.wy;
    float sx = cam.screenCenterX + (rx - ry) * TILE_HALF_W;
    float sy = cam.screenCenterY + (rx + ry) * TILE_HALF_H - wz * HEIGHT_SCALE;

    if (cam.shakeTimer > 0.0f) {
        sx += std::sin(cam.shakeTimer * 73.1f) * cam.shakeIntensity;
        sy += std::cos(cam.shakeTimer * 91.7f) * cam.shakeIntensity;
    }
    return { sx, sy };
}

// Inverse projection from screen coordinates onto the ground plane (wz = 0).
inline Vector2 ScreenToWorldGround(float sx, float sy, const IsoCamera& cam) {
    float dx = (sx - cam.screenCenterX) / TILE_HALF_W;
    float dy = (sy - cam.screenCenterY) / TILE_HALF_H;
    float rx = 0.5f * (dx + dy);
    float ry = 0.5f * (dy - dx);
    return { cam.wx + rx, cam.wy + ry };
}

// Painter's algorithm sort key: back-to-front along the camera's (wx + wy) diagonal.
// Ground tiles sort before vertical objects/entities at the same (wx + wy) via layerBias.
inline float PainterSortKey(float wx, float wy, float wz, int layerBias = 0) {
    return (wx + wy) * 1000.0f + wz * 0.1f + static_cast<float>(layerBias) * 10.0f;
}

inline float Dist2D(float x1, float y1, float x2, float y2) {
    float dx = x2 - x1;
    float dy = y2 - y1;
    return std::sqrt(dx * dx + dy * dy);
}

inline float Clamp(float v, float lo, float hi) {
    return std::max(lo, std::min(hi, v));
}

} // namespace iso
