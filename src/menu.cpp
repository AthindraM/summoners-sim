#include "menu.h"
#include "raylib.h"
#include "champion.h"   // MAX_LEVEL
#include "champion_defs.h"
#include "skills.h"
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

static SkillPriority priority_for(const std::string& champion) {
    return make_priority(get_def(champion).skill_order);
}

// the name of the ability in a slot, read off a throwaway instance
static std::string ability_name(const ChampionDef& def, int slot) {
    if (!def.abilities[slot]) return "-";
    return def.abilities[slot](1)->name;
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
    if (n > 0 && !s.ranks_ready) {   // first time: a full default skill build for each side
        s.left_ranks = auto_ranks(s.left_level, priority_for(names[s.left]));
        s.right_ranks = auto_ranks(s.right_level, priority_for(names[s.right]));
        s.ranks_ready = true;
    }

    draw_centered("Summoner's Sim", W / 2, 60, 48, RAYWHITE);

    // One column per side: champion picker (arrows skip the champion on the other side), a level
    // slider, and the ability ranks. Changing the champion resets the ranks to a default build;
    // changing the level keeps the ranks that are still legal and spends any new skill points.
    auto side = [&](int cx, const char* heading, int& idx, int other, int& level, SkillRanks& ranks) {
        draw_centered(heading, cx, 170, 24, GRAY);
        bool can_change = n >= 2 && next_champion(idx, other, n, 1) != idx;
        int picked = idx;
        if (draw_button({(float)cx - 170, 210, 50, 50}, "<", can_change)) idx = next_champion(idx, other, n, -1);
        if (draw_button({(float)cx + 120, 210, 50, 50}, ">", can_change)) idx = next_champion(idx, other, n, 1);
        if (n > 0 && idx != picked) ranks = auto_ranks(level, priority_for(names[idx]));
        draw_centered(n > 0 ? names[idx].c_str() : "-", cx, 222, 32, RAYWHITE);

        draw_centered(TextFormat("Level %d", level), cx, 300, 24, RAYWHITE);
        int before = level;
        draw_slider({(float)cx - 150, 340, 300, 24}, level, 1, MAX_LEVEL);
        SkillPriority priority = n > 0 ? priority_for(names[idx]) : SkillPriority{};
        if (n > 0 && level != before) {
            fit_ranks(ranks, level, priority);
            auto_fill(ranks, level, priority);
        }

        draw_centered(TextFormat("Skill points left: %d", skill_points_left(ranks, level)), cx, 385, 20, GRAY);
        const ChampionDef* def = n > 0 ? &get_def(names[idx]) : nullptr;
        for (int slot : {Slot::Q, Slot::W, Slot::E, Slot::R}) {
            float y = 412.0f + 34.0f * (slot - 1);
            bool exists = def && def->abilities[slot];
            std::string label = def ? ability_name(*def, slot) : "-";
            DrawText(TextFormat("%c  %s", "PQWER"[slot], label.c_str()), cx - 160, (int)y + 6, 18, exists ? RAYWHITE : GRAY);
            if (draw_button({(float)cx + 30, y, 30, 30}, "-", exists && can_rank_down(ranks, slot))) ranks[slot]--;
            draw_centered(TextFormat("%d/%d", ranks[slot], max_rank_of(slot)), cx + 90, (int)y + 6, 18, RAYWHITE);
            if (draw_button({(float)cx + 120, y, 30, 30}, "+", exists && can_rank_up(ranks, slot, level))) ranks[slot]++;
        }
        if (draw_button({(float)cx - 160, 556, 90, 30}, "Auto", n > 0)) ranks = auto_ranks(level, priority);
    };
    side(W / 4, "Champion 1", s.left, s.right, s.left_level, s.left_ranks);
    side(3 * W / 4, "Champion 2", s.right, s.left, s.right_level, s.right_ranks);

    if (draw_button({(float)W / 2 - 50, 215, 100, 40}, "Swap", n >= 2)) {
        std::swap(s.left, s.right);
        std::swap(s.left_level, s.right_level);
        std::swap(s.left_ranks, s.right_ranks);
    }

    if (n < 2) draw_centered("Need at least two champions to fight", W / 2, 400, 24, RED);

    MenuAction action = MenuAction::None;
    if (draw_button({(float)W / 2 - 100, 440, 200, 60}, "Start Battle", n >= 2 && s.left != s.right)) action = MenuAction::Start;
    if (draw_button({(float)W / 2 - 100, 520, 200, 50}, "Exit")) action = MenuAction::Exit;
    return action;
}
