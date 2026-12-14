#pragma once
#include <string>
#include <vector>
#include "ability.h"

struct MenuState {
    int left = 0;           // champion on the left side (index into the champion name list)
    int right = 1;          // champion on the right side
    int left_level = 1;
    int right_level = 1;
    SkillRanks left_ranks{};    // what Q/W/E/R are ranked at on each side
    SkillRanks right_ranks{};
    bool ranks_ready = false;   // set once the default skill builds have been made
};

enum class MenuAction { None, Start, Exit };

// The next champion index in direction dir (+1 or -1) that isn't `other`, wrapping around the list.
// Returns `current` when there is nothing else to pick.
int next_champion(int current, int other, int count, int dir);

// Draws the main menu and handles its buttons. Call between BeginDrawing() and EndDrawing().
MenuAction draw_menu(MenuState& state, const std::vector<std::string>& names, int width, int height);
