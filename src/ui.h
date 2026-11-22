#pragma once
#include "champion.h"

// Name, HP bar, and stat list for one champion.
void draw_stats_panel(const Champion& c, int x, int y, int width);

// Draws a button and returns true on the frame it is clicked. A disabled button is grayed out
// and never clicks.
bool draw_button(Rectangle rect, const char* label, bool enabled = true);

// Draws a slider for a whole number from lo to hi (click or drag on it). Returns true if the value changed.
bool draw_slider(Rectangle rect, int& value, int lo, int hi);
