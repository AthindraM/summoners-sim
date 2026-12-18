#include "ui.h"
#include <algorithm>
#include <cmath>
#include <string>
#include <cstdio>

void draw_stats_panel(const Champion& c, int x, int y, int width) {
    DrawText(TextFormat("%s  Lv %d", c.def->name.c_str(), c.level), x, y, 30, RAYWHITE);
    y += 44;

    DrawText(TextFormat("HP  %d / %d", c.health, c.max_health), x, y, 20, RAYWHITE);
    y += 28;
    // HP bar: green = current HP, then the shields (shown on the bar but not in the HP number): white
    // for one that blocks anything, orange for one that only blocks physical damage, purple for magic.
    // The bar's scale is max HP, or HP + shields when that is bigger. Small ticks mark every
    // 100 HP and large ticks every 1000 HP (a kind of tick is skipped if it would be crowded).
    const int bar_h = 14;
    float total = (float)std::max(c.max_health, c.health + c.total_shield());
    float scale = total > 0.0f ? width / total : 0.0f;
    DrawRectangle(x, y, width, bar_h, DARKGRAY);
    DrawRectangle(x, y, (int)(c.health * scale), bar_h, GREEN);
    int so_far = c.health;
    for (auto [amount, color] : {std::pair{c.shield, WHITE}, std::pair{c.physical_shield, SHIELD_PHYSICAL_COLOR},
                                 std::pair{c.magic_shield, SHIELD_MAGIC_COLOR}}) {
        if (amount <= 0) continue;
        int from = (int)(so_far * scale);
        so_far += amount;
        DrawRectangle(x + from, y, (int)(so_far * scale) - from, bar_h, color);
    }
    auto draw_ticks = [&](int step, int tick_h) {
        if (step * scale < 3.0f) return;
        for (int hp = step; hp < total; hp += step) {
            if (step == 100 && hp % 1000 == 0) continue;   // the large tick covers it
            int tx = x + (int)(hp * scale);
            DrawLine(tx, y + bar_h - tick_h, tx, y + bar_h, Color{0, 0, 0, 160});
        }
    };
    draw_ticks(100, 5);
    draw_ticks(1000, bar_h);
    y += bar_h + 4;

    // Mana bar, just below: blue for the mana left, with the number on it. Champions without mana skip it.
    if (c.uses_mana()) {
        const int mana_h = 12;
        int mana_now = (int)c.mana;
        DrawRectangle(x, y, width, mana_h, DARKGRAY);
        DrawRectangle(x, y, (int)(width * c.mana / c.max_mana), mana_h, Color{50, 120, 230, 255});
        const char* text = TextFormat("%d / %d", mana_now, c.max_mana);
        DrawText(text, x + (width - MeasureText(text, 10)) / 2, y + 1, 10, RAYWHITE);
        y += mana_h;
    }
    y += 16;

    const int line = 26;
    DrawText(TextFormat("Health regen:   %.1f /s", c.health_regen / REGEN_PERIOD), x, y, 20, RAYWHITE); y += line;   // stat is per 5s; shown per second
    DrawText(TextFormat("Attack damage:  %d", c.attack_damage), x, y, 20, RAYWHITE); y += line;
    DrawText(TextFormat("Ability power:  %d", c.ability_power), x, y, 20, RAYWHITE); y += line;
    DrawText(TextFormat("Armor:          %d", c.armor), x, y, 20, RAYWHITE);         y += line;
    DrawText(TextFormat("Magic resist:   %d", c.magic_resist), x, y, 20, RAYWHITE);  y += line;
    DrawText(TextFormat("Move speed:     %d", (int)std::lround(c.current_speed())), x, y, 20, RAYWHITE);
    y += line + 14;

    // P / Q / W / E / R: name and cooldown (gray while on cooldown, yellow while active)
    for (int i = 0; i < Slot::Count; i++) {
        const Ability* ab = c.abilities[i].get();
        if (!ab) {
            DrawText(TextFormat("%c  -", "PQWER"[i]), x, y, 16, GRAY);
        } else {
            char status[16] = "";
            if (ab->cooldown_timer >= 10.0f) snprintf(status, sizeof status, "%.0fs", ab->cooldown_timer);
            else if (ab->cooldown_timer > 0.0f) snprintf(status, sizeof status, "%.1fs", ab->cooldown_timer);
            else if (i != Slot::P) snprintf(status, sizeof status, "ready");
            char rank[4] = "";   // the innate has no rank
            if (i != Slot::P) snprintf(rank, sizeof rank, "%d", ab->rank);
            Color col = ab->active() ? YELLOW : (ab->cooldown_timer > 0.0f ? GRAY : RAYWHITE);
            DrawText(TextFormat("%c%s  %s  %s", "PQWER"[i], rank, ab->name.c_str(), status), x, y, 16, col);
        }
        y += 22;
    }

    // abilities can add a line of their own (e.g. Nasus's Siphoning Strike stacks)
    for (int i = 0; i < Slot::Count; i++) {
        const Ability* ab = c.abilities[i].get();
        if (!ab) continue;
        std::string extra = ab->extra_status();
        if (extra.empty()) continue;
        DrawText(extra.c_str(), x, y, 16, GRAY);
        y += 22;
    }
}

bool draw_button(Rectangle r, const char* label, bool enabled) {
    Vector2 m = GetMousePosition();
    bool hover = enabled && m.x >= r.x && m.x <= r.x + r.width && m.y >= r.y && m.y <= r.y + r.height;
    DrawRectangleRec(r, !enabled ? Color{30, 30, 30, 255} : hover ? GRAY : DARKGRAY);
    DrawRectangleLinesEx(r, 2, enabled ? RAYWHITE : Color{70, 70, 70, 255});
    int size = (int)std::min(28.0f, r.height * 0.5f);
    DrawText(label, (int)(r.x + r.width / 2) - MeasureText(label, size) / 2, (int)(r.y + r.height / 2) - size / 2,
             size, enabled ? RAYWHITE : Color{90, 90, 90, 255});
    return hover && IsMouseButtonReleased(MOUSE_BUTTON_LEFT);
}

bool draw_slider(Rectangle r, int& value, int lo, int hi) {
    static const int* dragged = nullptr;   // the slider currently being dragged (its value's address)
    Vector2 m = GetMousePosition();
    bool hover = m.x >= r.x - 8 && m.x <= r.x + r.width + 8 && m.y >= r.y - 8 && m.y <= r.y + r.height + 8;
    int old = value;
    if (hover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) dragged = &value;
    if (!IsMouseButtonDown(MOUSE_BUTTON_LEFT) && dragged == &value) dragged = nullptr;
    if (dragged == &value) {   // keeps following the mouse even if it leaves the slider mid-drag
        float t = std::clamp((m.x - r.x) / r.width, 0.0f, 1.0f);
        value = lo + (int)std::lround(t * (hi - lo));
    }
    int track_y = (int)(r.y + r.height / 2);
    DrawRectangle((int)r.x, track_y - 2, (int)r.width, 4, DARKGRAY);
    for (int v = lo; v <= hi; v++) {   // a tick for every value
        int x = (int)(r.x + r.width * (v - lo) / (hi - lo));
        DrawLine(x, track_y - 6, x, track_y + 6, GRAY);
    }
    DrawCircle((int)(r.x + r.width * (value - lo) / (float)(hi - lo)), track_y, r.height / 2, RAYWHITE);
    return value != old;
}
