#pragma once
#include <algorithm>
#include <array>
#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include "raylib.h"

class Champion;

// Ability slots: Passive, Q, W, E, R. Usable as array indices: abilities[Slot::Q].
struct Slot { enum Index { P, Q, W, E, R, Count }; };

// What each slot is ranked at (0 = not learned). The innate slot (P) has no ranks and is ignored.
using SkillRanks = std::array<int, Slot::Count>;

// Pick the value for a rank (1-based) from a per-rank table: rank_value(COOLDOWNS, rank).
template <typename T, std::size_t N>
T rank_value(const T (&values)[N], int rank) {
    return values[std::clamp(rank, 1, (int)N) - 1];
}

// Who an ability is acting for and against.
struct AbilityContext {
    Champion& self;
    Champion& enemy;
};

// Base class for every ability. Each fighter gets its own instance, so an ability can
// keep its own state (timers, stacks) in member variables. Override only the hooks it needs.
class Ability {
public:
    std::string name;
    int slot{Slot::P};            // set by Champion when it builds its abilities
    int rank{1};                  // skill rank: 1 to 5 (Q/W/E), 1 to 3 (R); the innate stays at 1
    float cooldown{0.0f};         // seconds between casts (Q/W/E/R)
    float cooldown_timer{0.0f};   // seconds until it can be cast again
    float range{0.0f};            // edge-to-edge distance within which it casts
    float mana_cost{0.0f};        // spent on each cast; ignored by champions that don't use mana

    virtual ~Ability() = default;

    // Q/W/E/R: true when the ability should fire this step (default: off cooldown and in range)
    virtual bool wants_to_cast(const AbilityContext& ctx) const;

    // mana the next cast would cost (default: mana_cost; a free recast can return 0)
    virtual float cost() const { return mana_cost; }

    // true while the ability's effect is running; the stats panel shows its text in yellow
    virtual bool active() const { return false; }

    virtual void cast(const AbilityContext& /*ctx*/) {}                        // Q/W/E/R effect
    virtual void on_update(const AbilityContext& /*ctx*/, float /*dt*/) {}     // every physics step
    virtual void on_damage_taken(const AbilityContext& /*ctx*/, int /*dmg*/) {}  // ctx.self took dmg
    virtual void on_basic_hit(const AbilityContext& /*ctx*/, int /*dmg*/) {}     // ctx.self landed a basic hit
    virtual void on_damage_dealt(const AbilityContext& /*ctx*/, int /*dealt*/) {}   // ctx.self dealt damage (after mitigation)
    virtual void on_damage_received(const AbilityContext& /*ctx*/, int /*dealt*/, float /*raw*/) {}   // ctx.self took damage; raw = before mitigation

    // true while this ability has put the fight in a different arena (Mordekaiser's realm); fills in
    // its walls. That arena gets a teal border and the champions bounce off its walls instead.
    virtual bool arena_override(Rectangle& /*out*/) const { return false; }
    virtual void on_draw(const AbilityContext& /*ctx*/) const {}                // draw effects (after the champions)

    // optional extra line for the stats panel (e.g. a stack counter); empty = nothing to show
    virtual std::string extra_status() const { return {}; }
};

// A ChampionDef stores one factory per slot; every fight calls it with the ability's rank
// to build a fresh ability. Ability classes take the rank in their constructor.
using AbilityFactory = std::function<std::unique_ptr<Ability>(int)>;

template <typename T>
AbilityFactory make_ability() {
    return [](int rank) -> std::unique_ptr<Ability> { return std::make_unique<T>(rank); };
}

// Ticks status effects and cooldowns, runs on_update, and casts any ability that wants to fire.
void tick_abilities(Champion& self, Champion& enemy, float dt);

// Lets every ability of self draw itself. Call after both champions are drawn.
void draw_abilities(Champion& self, Champion& enemy);
