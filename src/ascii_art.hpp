#pragma once
#include <vector>
#include <string>
#include "raylib.h"

namespace ascii {

// Dark-fantasy ASCII palette
constexpr Color COL_BG_VOID      = { 10, 10, 14, 255 };
constexpr Color COL_STONE_DARK   = { 48, 50, 58, 255 };
constexpr Color COL_STONE_MID    = { 76, 80, 92, 255 };
constexpr Color COL_STONE_LIGHT  = { 112, 118, 134, 255 };
constexpr Color COL_MOSS         = { 58, 92, 62, 255 };
constexpr Color COL_ASH          = { 150, 152, 160, 255 };
constexpr Color COL_KNIGHT_STEEL = { 205, 214, 226, 255 };
constexpr Color COL_KNIGHT_ALLY  = { 130, 195, 255, 255 };
constexpr Color COL_KNIGHT_GOLD  = { 245, 200, 95, 255 };
constexpr Color COL_IFRAME_CYAN  = { 110, 240, 255, 200 };
constexpr Color COL_ESTUS_AMBER  = { 255, 175, 45, 255 };
constexpr Color COL_BLOOD_RED    = { 215, 48, 58, 255 };
constexpr Color COL_BONFIRE_HOT  = { 255, 130, 35, 255 };
constexpr Color COL_HOLLOW_BONE  = { 178, 168, 145, 255 };
constexpr Color COL_BOSS_ABYSS   = { 185, 95, 235, 255 };
constexpr Color COL_PARRY_FLASH  = { 255, 250, 160, 255 };
constexpr Color COL_UI_DIM       = { 120, 124, 136, 255 };
constexpr Color COL_UI_TEXT      = { 228, 224, 212, 255 };

inline void DrawAsciiCentered(const Font& font, const char* text, float cx, float cy, float fontSize, Color col) {
    Vector2 sz = MeasureTextEx(font, text, fontSize, 1.0f);
    DrawTextEx(font, text, { cx - sz.x * 0.5f, cy - sz.y * 0.5f }, fontSize, 1.0f, col);
}

// Draws a multi-line ASCII sprite anchored at its bottom-center (feet on the ground)
inline void DrawAsciiSprite(const Font& font, const std::vector<std::string>& lines,
                            float footX, float footY, float fontSize, Color col, bool flipX = false) {
    float lineH = fontSize * 0.92f;
    int n = static_cast<int>(lines.size());
    for (int i = 0; i < n; ++i) {
        std::string line = lines[i];
        if (flipX) {
            std::string rev;
            rev.reserve(line.size());
            for (int k = static_cast<int>(line.size()) - 1; k >= 0; --k) {
                char c = line[k];
                if (c == '/') c = '\\';
                else if (c == '\\') c = '/';
                else if (c == '(') c = ')';
                else if (c == ')') c = '(';
                else if (c == '[') c = ']';
                else if (c == ']') c = '[';
                else if (c == '<') c = '>';
                else if (c == '>') c = '<';
                rev.push_back(c);
            }
            line = rev;
        }
        float y = footY - (n - i) * lineH;
        Vector2 sz = MeasureTextEx(font, line.c_str(), fontSize, 0.5f);
        DrawTextEx(font, line.c_str(), { footX - sz.x * 0.5f, y }, fontSize, 0.5f, col);
    }
}

// Knight ASCII art frames
inline const std::vector<std::string>& GetKnightIdle(int frame) {
    static const std::vector<std::string> f0 = {
        "  _O_  ",
        " /[H]\\ ",
        "  | |  ",
        " _/ \\_ "
    };
    static const std::vector<std::string> f1 = {
        "  _O_  ",
        " /[H]\\|",
        "  | |  ",
        " _/ \\_ "
    };
    return (frame % 2 == 0) ? f0 : f1;
}

inline const std::vector<std::string>& GetKnightWalk(int frame) {
    static const std::vector<std::string> f0 = {
        "  _O_  ",
        " /[H]\\/",
        "  | |  ",
        " /   \\ "
    };
    static const std::vector<std::string> f1 = {
        "  _O_  ",
        " /[H]\\ ",
        "  | |  ",
        "  / \\  "
    };
    return (frame % 2 == 0) ? f0 : f1;
}

inline const std::vector<std::string>& GetKnightRoll(int frame) {
    static const std::vector<std::string> f0 = {
        "  .~.  ",
        " (@O@) ",
        "  '~'  "
    };
    static const std::vector<std::string> f1 = {
        "  .-.  ",
        " (*o*) ",
        "  '-'  "
    };
    return (frame % 2 == 0) ? f0 : f1;
}

inline const std::vector<std::string>& GetKnightBlock() {
    static const std::vector<std::string> f = {
        "  _O_  ",
        " [|H]\\ ",
        " [|]|  ",
        " _/ \\_ "
    };
    return f;
}

inline const std::vector<std::string>& GetKnightParry() {
    static const std::vector<std::string> f = {
        " \\_O_/ ",
        " [|H]  ",
        "  | |  ",
        " _/ \\_ "
    };
    return f;
}

inline const std::vector<std::string>& GetKnightAttackWindup() {
    static const std::vector<std::string> f = {
        " \\_O_  ",
        "  [H]\\ ",
        "  | |  ",
        " _/ \\_ "
    };
    return f;
}

inline const std::vector<std::string>& GetKnightAttackActive() {
    static const std::vector<std::string> f = {
        "  _O_ /",
        " /[H]==*",
        "  | | \\",
        " _/ \\_ "
    };
    return f;
}

inline const std::vector<std::string>& GetKnightHeavyActive() {
    static const std::vector<std::string> f = {
        "  _O_//",
        " /[H]===*",
        "  | |\\\\",
        " _/ \\_ "
    };
    return f;
}

inline const std::vector<std::string>& GetKnightHeal() {
    static const std::vector<std::string> f = {
        " +_O_+ ",
        " /[H]\\ ",
        "  | |  ",
        " _/ \\_ "
    };
    return f;
}

inline const std::vector<std::string>& GetKnightStagger() {
    static const std::vector<std::string> f = {
        "  _X_  ",
        " /[H]\\ ",
        "  / \\  ",
        " _/ \\_ "
    };
    return f;
}

// Enemy ASCII sprites
inline const std::vector<std::string>& GetHollowSoldier(bool windingUp, bool attacking) {
    static const std::vector<std::string> idle = {
        "  (o)  ",
        " /| |\\ ",
        "  | |  ",
        "  / \\  "
    };
    static const std::vector<std::string> windup = {
        " !(o)! ",
        " \\| |  ",
        "  | |  ",
        "  / \\  "
    };
    static const std::vector<std::string> atk = {
        "  (o)  ",
        " /| |--*",
        "  | |  ",
        " _/ \\_ "
    };
    if (attacking) return atk;
    if (windingUp) return windup;
    return idle;
}

inline const std::vector<std::string>& GetAbyssalBoss(bool windingUp, bool attacking, bool staggered) {
    static const std::vector<std::string> idle = {
        "  /^\\  ",
        " [O_O] ",
        " /|#|\\|",
        " /| |\\|",
        " _/ \\_ "
    };
    static const std::vector<std::string> windup = {
        " !/^\\! ",
        "\\[O_O] ",
        " \\|#|\\ ",
        "  | |  ",
        " _/ \\_ "
    };
    static const std::vector<std::string> atk = {
        "  /^\\  ",
        " [O_O] ",
        " /|#|====*",
        "  | |  ",
        " _/ \\_ "
    };
    static const std::vector<std::string> stag = {
        "  /^\\  ",
        " [X_X] ",
        " /|#|\\ ",
        "  / \\  ",
        " _/ \\_ "
    };
    if (staggered) return stag;
    if (attacking) return atk;
    if (windingUp) return windup;
    return idle;
}

inline const std::vector<std::string>& GetBonfireSprite(int frame) {
    static const std::vector<std::string> f0 = {
        "   *   ",
        "  (^)  ",
        " (***) ",
        " /###\\ "
    };
    static const std::vector<std::string> f1 = {
        "  * *  ",
        "  ~^~  ",
        " (*^*) ",
        " /###\\ "
    };
    return (frame % 2 == 0) ? f0 : f1;
}

} // namespace ascii
