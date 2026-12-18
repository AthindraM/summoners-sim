#pragma once
#include "raylib.h"
#include "raymath.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <string>
#include <vector>
#include "ability.h"

inline constexpr int MAX_LEVEL = 18;

// Colors of shields that only block one damage type (HP bar and rings around the champion).
inline constexpr Color SHIELD_PHYSICAL_COLOR{255, 150, 40, 255};   // orange
inline constexpr Color SHIELD_MAGIC_COLOR{170, 80, 230, 255};      // purple

// Health regen is "HP per 5 seconds", as in League: a stat of 10 heals 2 HP every second.
inline constexpr float REGEN_PERIOD = 5.0f;

// How much of its growth a stat has at a given level: League's curve (n-1) * (0.7025 + 0.0175 * (n-1)).
// It is 0 at level 1 (base stats only) and 17 at level 18. Change it here to change every stat.
inline float level_factor(int level) {
    double n = level - 1;
    return (float)(n * (0.7025 + 0.0175 * n));
}

inline int stat_at_level(int base, float growth, int level) {
    return (int)std::lround(base + growth * level_factor(level));
}

// Static data for one champion. One of these exists per champion and is shared
// by every instance of that champion in a battle.
struct ChampionDef {
    std::string name;
    std::string sprite_path;
    float radius{25.0f};
    int health{0};
    float health_regen{0};     // HP per 5 seconds
    int movement_speed{100};   // pixels per second
    int armor{0};
    int magic_resist{0};
    int attack_damage{0};
    int ability_power{0};
    // Growth per level: a stat at level n is base + growth x level_factor(n), so the plain
    // stats above are the base values and these are what each level adds on top.
    float health_growth{0};
    float health_regen_growth{0};
    float armor_growth{0};
    float magic_resist_growth{0};
    float attack_damage_growth{0};
    // Mana: 0 = the champion doesn't use mana (no mana bar, abilities cost nothing).
    int mana{0};
    float mana_growth{0};
    float mana_regen{0};       // mana per 5 seconds
    float mana_regen_growth{0};
    std::array<int, 3> skill_order{Slot::Q, Slot::E, Slot::W};   // default max order of the basic abilities
    std::array<AbilityFactory, Slot::Count> abilities{};   // indexed by Slot; empty slots are skipped
    Texture2D sprite{};        // filled in by load_champion_defs()
};

// A champion actually fighting in a battle. Stats are copied from the def so
// they can change mid-fight (damage, buffs) without touching the def.
class Champion {
public:
    const ChampionDef* def;
    int level;                // 1 to MAX_LEVEL; sets the stats below
    int max_health;
    int base_max_health;      // max health from level alone; bonus health = max_health - this
    int health;
    float health_regen;   // HP per 5 seconds; abilities can add to it
    int movement_speed;
    int armor;
    int magic_resist;
    int attack_damage;        // includes any bonus AD from abilities
    int base_attack_damage;   // attack damage at this level, before any bonus AD
    int ability_power;
    float radius;
    Vector2 pos{0, 0};
    Vector2 vel{0, 0};
    float attack_timer{0.0f};   // seconds until this champion can land another hit
    bool can_attack{true};      // false while casting something that blocks basic attacks
    int shield{0};              // absorbs damage before health; not part of health or max_health
    int physical_shield{0};     // like shield, but only absorbs physical damage (Camille's passive)
    int magic_shield{0};        // like shield, but only absorbs magic damage
    float bonus_attack_speed{0.0f};   // 0.5 = basic attacks come 50% faster
    float basic_true_share{0.0f};     // fraction of a basic attack's damage dealt as true damage instead
    float physical_dealt_raw{0.0f};   // damage dealt this fight before mitigation, by type
    float magic_dealt_raw{0.0f};
    float damage_reduction{0.0f};   // fraction of incoming damage ignored (0.25 = 25% less)
    float slow{0.0f};           // fraction of move speed lost (0.9 = 90% slower)
    float tenacity{0.0f};       // fraction crowd control durations are shortened by (0.6 = 60%)
    float regen_buffer{0.0f};   // fractional HP carried between steps
    float armor_pen{0.0f};      // fraction of the target's armor this champion's physical damage ignores
    float magic_pen{0.0f};      // fraction of the target's magic resist this champion's magic damage ignores
    float life_steal{0.0f};     // fraction of basic attack damage dealt that is healed back
    float size_bonus{0.0f};     // added to the size: radius = base radius x (1 + size_bonus); effects stack additively
    float cripple{0.0f};        // fraction of attack speed lost: basic attacks come this much slower
    float silence_timer{0.0f};  // seconds left unable to cast abilities
    float airborne_timer{0.0f}; // seconds left unable to move, attack or cast
    Rectangle arena{0, 0, 0, 0};  // the arena this fight is in (set when the fight starts)
    int stand_still{0};         // casts currently holding this champion in place (> 0 = doesn't move)
    struct SlowEffect { float amount; float timer; int source; };   // source 0 = anonymous
    std::vector<SlowEffect> slow_effects;   // active slows; the strongest one is `slow`
    int max_mana{0};            // 0 = doesn't use mana
    float mana{0.0f};           // current mana (fractional, so slow regen isn't lost)
    float mana_regen{0.0f};     // mana per 5 seconds
    SkillRanks skill_ranks{};   // what each ability slot was ranked at (0 = not learned)
    std::array<std::unique_ptr<Ability>, Slot::Count> abilities;   // indexed by Slot

    // ranks: what to rank Q/W/E/R at (0 = not learned). Without it, every ability the def has is learned at rank 1.
    explicit Champion(const ChampionDef& d, int lvl = 1, const SkillRanks* ranks = nullptr)
        : def(&d), level(std::clamp(lvl, 1, MAX_LEVEL)),
          max_health(stat_at_level(d.health, d.health_growth, level)), base_max_health(max_health),
          health(max_health),
          health_regen(d.health_regen + d.health_regen_growth * level_factor(level)),
          movement_speed(d.movement_speed),
          armor(stat_at_level(d.armor, d.armor_growth, level)),
          magic_resist(stat_at_level(d.magic_resist, d.magic_resist_growth, level)),
          attack_damage(stat_at_level(d.attack_damage, d.attack_damage_growth, level)),
          base_attack_damage(attack_damage),
          ability_power(d.ability_power), radius(d.radius) {
        max_mana = stat_at_level(d.mana, d.mana_growth, level);
        mana = (float)max_mana;
        mana_regen = d.mana_regen + d.mana_regen_growth * level_factor(level);
        for (int i = 0; i < Slot::Count; i++) {
            int r = (i == Slot::P) ? 1 : (ranks ? (*ranks)[i] : 1);
            if (i != Slot::P) skill_ranks[i] = r;
            if (!d.abilities[i] || r <= 0) continue;   // no such ability, or not learned
            abilities[i] = d.abilities[i](r);
            abilities[i]->slot = i;
            abilities[i]->rank = r;
        }
    }

    // Heal by a (possibly fractional) amount; the fractional part carries over between steps.
    void heal(float amount) {
        if (health <= 0) return;   // the dead don't heal
        regen_buffer += amount;
        int whole = (int)regen_buffer;
        regen_buffer -= whole;
        health = std::min(health + whole, max_health);
    }

    // Base regeneration: health_regen HP and mana_regen mana every REGEN_PERIOD (5) seconds.
    void regen(float dt) {
        heal(health_regen * dt / REGEN_PERIOD);
        if (health > 0) mana = std::min((float)max_mana, mana + mana_regen * dt / REGEN_PERIOD);
    }

    bool uses_mana() const { return max_mana > 0; }

    // Recompute the radius after size_bonus changed.
    void refresh_size() { radius = def->radius * (1.0f + size_bonus); }

    // ---- crowd control ----
    // A slow with a non-zero source id replaces that source's earlier slow instead of stacking with it,
    // so an effect that changes over time (Nasus's Wither) can refresh itself every step.
    void apply_slow(float amount, float duration, int source = 0) {
        if (duration <= 0.0f) return;
        bool found = false;
        if (source != 0) {
            for (auto& e : slow_effects) if (e.source == source) { e.amount = amount; e.timer = duration; found = true; }
        }
        if (!found) slow_effects.push_back({amount, duration, source});
        slow = 0.0f;
        for (auto& e : slow_effects) slow = std::max(slow, e.amount);
    }
    bool has_slow_from(int source) const {
        for (const auto& e : slow_effects) if (e.source == source) return true;
        return false;
    }
    int total_shield() const { return shield + physical_shield + magic_shield; }
    void cleanse_slows() { slow_effects.clear(); slow = 0.0f; }
    void apply_silence(float duration) { silence_timer = std::max(silence_timer, duration); }
    void apply_airborne(float duration) { airborne_timer = std::max(airborne_timer, duration); }
    bool is_airborne() const { return airborne_timer > 0.0f; }
    bool can_move() const { return !is_airborne() && stand_still <= 0; }
    bool can_cast() const { return silence_timer <= 0.0f && airborne_timer <= 0.0f; }

    // Counts the effects down once per physics step; `slow` becomes the strongest one still running.
    void tick_status(float dt) {
        silence_timer = std::max(0.0f, silence_timer - dt);
        airborne_timer = std::max(0.0f, airborne_timer - dt);
        if (slow_effects.empty()) return;
        float strongest = 0.0f;
        for (auto& e : slow_effects) e.timer -= dt;
        slow_effects.erase(std::remove_if(slow_effects.begin(), slow_effects.end(),
                                          [](const SlowEffect& e) { return e.timer <= 0.0f; }),
                           slow_effects.end());
        for (auto& e : slow_effects) strongest = std::max(strongest, e.amount);
        slow = strongest;
    }

    // Duration of a crowd control effect on this champion, after tenacity.
    float cc_duration(float base) const { return base * (1.0f - std::clamp(tenacity, 0.0f, 1.0f)); }

    // movement_speed after slows (never fully stopped, so the direction of travel is kept)
    float current_speed() const { return movement_speed * (1.0f - std::min(slow, 0.99f)); }

    void set_direction(Vector2 dir) {
        vel = Vector2Scale(Vector2Normalize(dir), current_speed());
    }

    // keep speed locked to movement_speed (collisions only change direction)
    void enforce_speed() {
        vel = Vector2Scale(Vector2Normalize(vel), current_speed());
    }

    void draw() const {
        if (def->sprite.id == 0) {                 // sprite missing: magenta placeholder
            DrawCircleV(pos, radius, MAGENTA);
            return;
        }
        Rectangle src{0, 0, (float)def->sprite.width, (float)def->sprite.height};
        Rectangle dst{pos.x - radius, pos.y - radius, radius * 2.0f, radius * 2.0f};   // follows the current size
        DrawTexturePro(def->sprite, src, dst, Vector2{0, 0}, 0.0f, WHITE);
    }
};

// true while one of the champions' abilities (Mordekaiser's Realm of Death) has put the fight in a
// different arena; fills in its walls.
bool arena_override(const Champion& a, const Champion& b, Rectangle& out);
