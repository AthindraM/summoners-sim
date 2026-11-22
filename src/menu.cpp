#include "menu.h"
#include "raylib.h"
#include "champion.h"   // MAX_LEVEL
#include "ui.h"
#include <algorithm>

int next_champion(int current, int other, int count, int dir) {
    if (count <= 0) return current;
    int idx = current;
    for (int i = 0; i < count; i++) {
        idx = ((idx + dir) % count + count) % count;
        if (idx != other && idx != current) return idx;
    }
    return current;
}

static void draw_centered(const char* text, int cx, int y, int size, Color color) {
    DrawText(text, cx - MeasureText(text, size) / 2, y, size, color);
}

MenuAction draw_menu(MenuState& s, const std::vector<std::string>& names, int W, int /*H*/) {
    int n = (int)names.size();

    // keep the selection valid: in range, and never the same champion on both sides
    if (n > 0) {
        s.left = std::clamp(s.left, 0, n - 1);
        s.right = std::clamp(s.right, 0, n - 1);
    }
    if (n >= 2 && s.left == s.right) s.right = next_champion(s.right, s.left, n, 1);
    s.left_level = std::clamp(s.left_level, 1, MAX_LEVEL);
    s.right_level = std::clamp(s.right_level, 1, MAX_LEVEL);

    draw_centered("Summoner's Sim", W / 2, 60, 48, RAYWHITE);

    // one column per side: champion picker (arrows skip the champion on the other side) and a level slider
    auto side = [&](int cx, const char* heading, int& idx, int other, int& level) {
        draw_centered(heading, cx, 170, 24, GRAY);
        bool can_change = n >= 2 && next_champion(idx, other, n, 1) != idx;
        if (draw_button({(float)cx - 170, 210, 50, 50}, "<", can_change)) idx = next_champion(idx, other, n, -1);
        if (draw_button({(float)cx + 120, 210, 50, 50}, ">", can_change)) idx = next_champion(idx, other, n, 1);
        draw_centered(n > 0 ? names[idx].c_str() : "-", cx, 222, 32, RAYWHITE);
        draw_centered(TextFormat("Level %d", level), cx, 300, 24, RAYWHITE);
        draw_slider({(float)cx - 150, 340, 300, 24}, level, 1, MAX_LEVEL);
    };
    side(W / 4, "Champion 1", s.left, s.right, s.left_level);
    side(3 * W / 4, "Champion 2", s.right, s.left, s.right_level);

    if (draw_button({(float)W / 2 - 50, 215, 100, 40}, "Swap", n >= 2)) {
        std::swap(s.left, s.right);
        std::swap(s.left_level, s.right_level);
    }

    if (n < 2) draw_centered("Need at least two champions to fight", W / 2, 400, 24, RED);

    MenuAction action = MenuAction::None;
    if (draw_button({(float)W / 2 - 130, 440, 260, 60}, "Start Battle", n >= 2 && s.left != s.right)) action = MenuAction::Start;
    if (draw_button({(float)W / 2 - 130, 520, 260, 50}, "Exit")) action = MenuAction::Exit;
    return action;
}
