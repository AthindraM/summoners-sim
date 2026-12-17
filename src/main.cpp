#include "raylib.h"
#include "raymath.h"
#include <algorithm>
#include <cmath>
#include <random>
#include <string>
#include <vector>
#include "champion.h"
#include "champion_defs.h"
#include "combat.h"
#include "menu.h"
#include "physics.h"
#include "skills.h"
#include "ui.h"

enum class Screen { Menu, Battle };

std::mt19937 rng{std::random_device{}()};   // use a fixed seed like rng{42} to replay a run
float rand_range(float lo, float hi) {
    return std::uniform_real_distribution<float>(lo, hi)(rng);
}

int main() {
    const int W = 1100, H = 700;
    const float ARENA_SIZE = 600.0f;
    const Rectangle arena{(W - ARENA_SIZE) / 2.0f, (H - ARENA_SIZE) / 2.0f, ARENA_SIZE, ARENA_SIZE};
    const int PANEL_W = 220;
    const float DT = 1.0f / 120.0f;   // fixed physics step
    const float RESTITUTION = 1.0f;   // fully elastic

    InitWindow(W, H, "Summoner's Sim");
    SetTargetFPS(60);
    ChangeDirectory(GetApplicationDirectory());   // so "assets/..." paths resolve
    load_champion_defs();

    // what the menu offers, and what it has picked so far
    const std::vector<std::string> names = champion_names();
    MenuState menu;
    menu.right = names.size() > 1 ? 1 : 0;
    std::string left_name = names[menu.left], right_name = names[menu.right];
    int left_level = 1, right_level = 1;
    SkillRanks left_ranks{}, right_ranks{};

    Champion a(get_def(left_name), left_level);   // placeholders until a battle starts
    Champion b(get_def(right_name), right_level);
    float accumulator = 0.0f;
    bool fight_over = false;
    Screen screen = Screen::Menu;
    bool quit = false;

    // (re)start a fight: fresh champions at random spots and directions
    auto reset_fight = [&]() {
        a = Champion(get_def(left_name), left_level, &left_ranks);
        b = Champion(get_def(right_name), right_level, &right_ranks);
        a.arena = b.arena = arena;

        // a spawns in the left half of the arena, b in the right half, so they never start overlapping
        float mid_x = arena.x + arena.width / 2.0f;
        a.pos = {rand_range(arena.x + a.radius, mid_x - a.radius),
                 rand_range(arena.y + a.radius, arena.y + arena.height - a.radius)};
        b.pos = {rand_range(mid_x + b.radius, arena.x + arena.width - b.radius),
                 rand_range(arena.y + b.radius, arena.y + arena.height - b.radius)};

        float angle_a = rand_range(0, 2 * PI);
        float angle_b = rand_range(0, 2 * PI);
        a.set_direction({cosf(angle_a), sinf(angle_a)});
        b.set_direction({cosf(angle_b), sinf(angle_b)});

        accumulator = 0.0f;
        fight_over = false;
    };

    while (!quit && !WindowShouldClose()) {
        if (screen == Screen::Menu) {
            BeginDrawing();
            ClearBackground(BLACK);
            MenuAction action = draw_menu(menu, names, W, H);
            EndDrawing();
            if (action == MenuAction::Exit) quit = true;
            if (action == MenuAction::Start) {
                left_name = names[menu.left];
                right_name = names[menu.right];
                left_level = menu.left_level;
                right_level = menu.right_level;
                left_ranks = menu.left_ranks;
                right_ranks = menu.right_ranks;
                reset_fight();
                screen = Screen::Battle;
            }
            continue;
        }

        if (IsKeyPressed(KEY_R)) reset_fight();

        if (!fight_over) {
            accumulator += std::min(GetFrameTime(), 0.25f);

            while (accumulator >= DT && !fight_over) {
                Rectangle walls = arena;
                arena_override(a, b, walls);   // a realm swaps in its own walls
                for (Champion* c : {&a, &b}) {
                    if (c->can_move()) c->pos = Vector2Add(c->pos, Vector2Scale(c->vel, DT));
                    bounce_off_walls(*c, walls);
                }

                bool colliding = resolve_collision(a, b, RESTITUTION);
                if (colliding) {
                    a.vel = Vector2Rotate(a.vel, rand_range(-0.05f, 0.05f));  // about +-3 degrees
                    b.vel = Vector2Rotate(b.vel, rand_range(-0.05f, 0.05f));
                }
                a.regen(DT);
                b.regen(DT);
                tick_combat(a, b, colliding, DT);
                tick_abilities(a, b, DT);
                tick_abilities(b, a, DT);

                a.enforce_speed();
                b.enforce_speed();
                accumulator -= DT;

                if (a.health <= 0 || b.health <= 0) fight_over = true;
            }
        }

        BeginDrawing();
        ClearBackground(BLACK);
        Rectangle realm;
        if (arena_override(a, b, realm)) {   // the real arena fades, the realm gets a teal border
            DrawRectangleLinesEx(arena, 3, Color{70, 70, 70, 255});
            DrawRectangleLinesEx(realm, 3, Color{0, 190, 170, 255});
        } else {
            DrawRectangleLinesEx(arena, 3, RAYWHITE);
        }
        if (a.health > 0) a.draw();   // the loser disappears
        if (b.health > 0) b.draw();
        draw_abilities(a, b);         // ability effects go on top of the champions
        draw_abilities(b, a);
        draw_stats_panel(a, 20, (int)arena.y, PANEL_W);
        draw_stats_panel(b, W - PANEL_W - 20, (int)arena.y, PANEL_W);

        bool restart = false, to_menu = false;
        if (fight_over) {
            float cx = arena.x + arena.width / 2, cy = arena.y + arena.height / 2;
            const char* msg = (a.health <= 0 && b.health <= 0) ? "Draw"
                            : (a.health > 0)                   ? TextFormat("%s wins", a.def->name.c_str())
                                                               : TextFormat("%s wins", b.def->name.c_str());
            DrawText(msg, (int)cx - MeasureText(msg, 48) / 2, (int)cy - 60, 48, RAYWHITE);
            restart = draw_button({cx - 170, cy + 10, 160, 48}, "Restart");
            to_menu = draw_button({cx + 10, cy + 10, 160, 48}, "Main Menu");
        }
        EndDrawing();

        if (restart) reset_fight();
        if (to_menu) screen = Screen::Menu;
    }

    unload_champion_defs();
    CloseWindow();
    return 0;
}
