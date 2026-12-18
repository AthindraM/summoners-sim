#pragma once
#include <algorithm>
#include <cmath>
#include <string>
#include "ability.h"
#include "champion.h"
#include "combat.h"

// Values below come from the League wiki's Nasus page; arrays are indexed by rank (rank 1 first).
// Ranges and radii are in pixels, scaled down from the game's units at about 0.37 pixels per unit.
// Mana costs: Siphoning Strike 20, Wither 80, Spirit Fire 60 / 70 / 80 / 90 / 100, Fury of the Sands 100.

// Passive (Soul Eater): life steal that grows with level, healing him for a share of the damage his
// basic attacks and Siphoning Strike deal. The wiki gives three tiers (10% / 15% / 20%) "based on
// level"; the level-13 start of the top tier is documented, the middle tier at level 7 is a guess
// that splits the 18 levels evenly.
class NasusPassive : public Ability {
    static constexpr float LIFE_STEAL[3] = {0.10f, 0.15f, 0.20f};
    static int tier(int level) { return level >= 13 ? 2 : level >= 7 ? 1 : 0; }
    bool applied = false;

public:
    explicit NasusPassive(int /*rank*/ = 1) { name = "Soul Eater"; }

    void on_update(const AbilityContext& ctx, float /*dt*/) override {
        if (applied) return;
        ctx.self.life_steal += LIFE_STEAL[tier(ctx.self.level)];
        applied = true;
    }
};

// Q (Siphoning Strike): cast automatically whenever it's off cooldown. His next basic attack within
// 10 seconds deals bonus physical damage (base + 1 per stack), heals him through life steal, and resets
// his attack timer. TWEAK: stacks are permanent and come from landing the empowered attack (10 per
// hit, the wiki's champion-kill amount) instead of from kills. The cooldown only starts counting once
// the empowerment ends, and runs twice as fast while Fury of the Sands is active.
// (Not implemented: the 50 bonus attack range and the uncancellable windup.)
class NasusQ : public Ability {
    static constexpr float EMPOWER_WINDOW = 10.0f;   // seconds to land the empowered attack
    static constexpr int   STACKS_PER_HIT = 10;
    static constexpr float COOLDOWN[5] = {7.5f, 6.5f, 5.5f, 4.5f, 3.5f};
    static constexpr float COST = 20.0f;
    static constexpr float BASE_DAMAGE[5] = {30, 50, 70, 90, 110};

    float empower_timer = 0.0f;
    int stacks = 0;

public:
    explicit NasusQ(int r = 1) {
        rank = r;
        name = "Siphoning Strike";
        cooldown = rank_value(COOLDOWN, rank);
        mana_cost = COST;
        range = 1e9f;   // no target needed: it fires whenever it's off cooldown
    }

    bool active() const override { return empower_timer > 0.0f; }
    std::string extra_status() const override { return "Siphon stacks: " + std::to_string(stacks); }

    void cast(const AbilityContext& ctx) override {
        empower_timer = EMPOWER_WINDOW;
        ctx.self.attack_timer = 0.0f;   // resets his basic attack timer
    }

    void on_update(const AbilityContext& ctx, float dt) override {
        empower_timer = std::max(0.0f, empower_timer - dt);
        if (empower_timer > 0.0f) {
            cooldown_timer = cooldown;   // the framework starts it at the cast; hold it until the attack is used
        } else {
            const Ability* fury = ctx.self.abilities[Slot::R].get();
            if (fury && fury->active() && cooldown_timer > 0.0f)
                cooldown_timer = std::max(0.0f, cooldown_timer - dt);   // a second tick off per step = half the cooldown
        }
    }

    void on_basic_hit(const AbilityContext& ctx, int /*dmg*/) override {
        if (empower_timer <= 0.0f) return;
        empower_timer = 0.0f;   // the empowerment is used up by this attack
        float raw = rank_value(BASE_DAMAGE, rank) + stacks;   // +100% of his stacks
        int dealt = deal_damage(ctx.self, ctx.enemy, raw, DamageType::Physical);
        ctx.self.heal(dealt * ctx.self.life_steal);           // it counts as basic damage, so life steal applies
        stacks += STACKS_PER_HIT;                             // permanent; the next Q benefits, not this one
    }
};

// W (Wither): cast automatically whenever it's off cooldown and the enemy is in range. After a 0.25
// second cast, the enemy is slowed and crippled (their attacks come slower) for 5 seconds, both
// starting at 35% / 26.25% and ramping up to the rank's maximum 4 seconds in. A cast the enemy walks
// out of is cancelled without using the cooldown. Tenacity shortens it, with the ramp compressed so
// the maximum is still reached. Cleansing the slow ends the whole effect.
class NasusW : public Ability {
    static constexpr float CAST_TIME = 0.25f;
    static constexpr float RANGE = 260.0f;             // pixels, center to center (700 units)
    static constexpr float DURATION = 5.0f;
    static constexpr float BASE_SLOW = 0.35f;
    static constexpr float BASE_CRIPPLE = 0.2625f;
    static constexpr float RAMP_FRACTION = 0.8f;       // the maximum is reached after this share of the duration
    static constexpr int   SOURCE = 7001;              // slow id, so Wither refreshes its own slow in place
    static constexpr float COOLDOWN[5] = {15, 14, 13, 12, 11};
    static constexpr float MAX_SLOW[5] = {0.47f, 0.59f, 0.71f, 0.83f, 0.95f};
    static constexpr float MAX_CRIPPLE[5] = {0.3525f, 0.4425f, 0.5325f, 0.6225f, 0.7125f};

    enum class State { Idle, Casting, Withering };
    State state = State::Idle;
    float timer = 0.0f;
    float duration = DURATION;

    bool in_range(const Champion& self, const Champion& enemy) const {
        return Vector2Distance(self.pos, enemy.pos) <= RANGE;
    }
    void finish(Champion& enemy) {
        enemy.cripple = 0.0f;
        state = State::Idle;
    }

public:
    explicit NasusW(int r = 1) {
        rank = r;
        name = "Wither";
        cooldown = rank_value(COOLDOWN, rank);
        mana_cost = 80.0f;
    }

    bool active() const override { return state == State::Withering; }

    bool wants_to_cast(const AbilityContext& ctx) const override {
        return state == State::Idle && cooldown_timer <= 0.0f && ctx.enemy.health > 0 && in_range(ctx.self, ctx.enemy);
    }

    void cast(const AbilityContext& /*ctx*/) override {
        state = State::Casting;
        timer = 0.0f;
    }

    void on_update(const AbilityContext& ctx, float dt) override {
        Champion& enemy = ctx.enemy;
        if (state == State::Casting) {
            timer += dt;
            if (enemy.health <= 0 || !in_range(ctx.self, enemy)) {   // target got away: cancelled, no cooldown
                state = State::Idle;
                cooldown_timer = 0.0f;
                return;
            }
            if (timer >= CAST_TIME) {
                state = State::Withering;
                timer = 0.0f;
                duration = enemy.cc_duration(DURATION);
            }
        } else if (state == State::Withering) {
            if (timer > 0.0f && !enemy.has_slow_from(SOURCE)) { finish(enemy); return; }   // cleansed
            timer += dt;
            if (timer >= duration || enemy.health <= 0) { finish(enemy); return; }
            float ramp = std::min(1.0f, timer / (duration * RAMP_FRACTION));
            float slow = BASE_SLOW + (rank_value(MAX_SLOW, rank) - BASE_SLOW) * ramp;
            enemy.apply_slow(slow, 0.05f, SOURCE);   // refreshed every step, so it fades quickly if this stops
            enemy.cripple = BASE_CRIPPLE + (rank_value(MAX_CRIPPLE, rank) - BASE_CRIPPLE) * ramp;
        }
    }
};

// E (Spirit Fire): cast automatically whenever it's off cooldown and the enemy is in range. After a
// 0.25 second cast aimed at where the enemy is, and a 0.264 second delay, the spot is hit for magic
// damage; the fire then stays for 5 seconds, dealing magic damage every second to an enemy inside it
// and cutting their armor while they stand in it (lingering 1 second after). The armor cut comes off
// the enemy's armor stat, so the stats panel shows it. It is drawn as a light blue circle: faint while
// it winds up, stronger once it lands.
class NasusE : public Ability {
    static constexpr float CAST_TIME = 0.25f;
    static constexpr float IMPACT_DELAY = 0.264f;
    static constexpr float RANGE = 245.0f;             // pixels, center to center (650 units)
    static constexpr float RADIUS = 150.0f;            // pixels (400 units)
    static constexpr float FIRE_DURATION = 5.0f;
    static constexpr float TICK = 1.0f;
    static constexpr int   TICKS = 5;
    static constexpr float LINGER = 1.0f;              // the armor cut stays this long after leaving the fire
    static constexpr float IMPACT_AP_RATIO = 0.60f;
    static constexpr float TICK_AP_RATIO = 0.12f;
    static constexpr float IMPACT_DAMAGE[5] = {50, 80, 110, 140, 170};
    static constexpr float TICK_DAMAGE[5] = {10, 16, 22, 28, 34};
    static constexpr float ARMOR_CUT[5] = {0.30f, 0.35f, 0.40f, 0.45f, 0.50f};   // of the target's armor

    enum class State { Idle, Casting, Landing, Burning };
    State state = State::Idle;
    Vector2 center{0, 0};      // where the fire is; fixed when the cast starts
    float timer = 0.0f;
    float fire_time = 0.0f;
    int ticks_done = 0;
    int armor_cut = 0;         // armor currently taken off the enemy (0 = none)
    float cut_timer = 0.0f;

    bool inside(const Champion& enemy) const {
        return enemy.health > 0 && Vector2Distance(center, enemy.pos) - enemy.radius <= RADIUS;
    }

    void tick_damage(const AbilityContext& ctx) {
        if (!inside(ctx.enemy)) return;
        deal_damage(ctx.self, ctx.enemy, rank_value(TICK_DAMAGE, rank) + TICK_AP_RATIO * ctx.self.ability_power,
                    DamageType::Magic);
    }

public:
    explicit NasusE(int r = 1) {
        rank = r;
        name = "Spirit Fire";
        cooldown = 12.0f;
        static constexpr float COST[5] = {60, 70, 80, 90, 100};
        mana_cost = rank_value(COST, rank);
    }

    bool active() const override { return state != State::Idle; }

    bool wants_to_cast(const AbilityContext& ctx) const override {
        return state == State::Idle && cooldown_timer <= 0.0f && ctx.enemy.health > 0 &&
               Vector2Distance(ctx.self.pos, ctx.enemy.pos) <= RANGE;
    }

    void cast(const AbilityContext& ctx) override {
        center = ctx.enemy.pos;   // aimed at where the enemy is right now
        state = State::Casting;
        timer = 0.0f;
    }

    void on_update(const AbilityContext& ctx, float dt) override {
        Champion& enemy = ctx.enemy;

        // the armor cut wears off even after the fire is gone
        if (cut_timer > 0.0f) {
            cut_timer -= dt;
            if (cut_timer <= 0.0f) {
                enemy.armor += armor_cut;
                armor_cut = 0;
                cut_timer = 0.0f;
            }
        }

        switch (state) {
        case State::Idle:
            return;
        case State::Casting:
            timer += dt;
            if (timer >= CAST_TIME) { state = State::Landing; timer = 0.0f; }
            return;
        case State::Landing:
            timer += dt;
            if (timer >= IMPACT_DELAY) {
                state = State::Burning;
                fire_time = 0.0f;
                ticks_done = 0;
                if (inside(enemy))
                    deal_damage(ctx.self, enemy, rank_value(IMPACT_DAMAGE, rank) + IMPACT_AP_RATIO * ctx.self.ability_power,
                                DamageType::Magic);
            }
            return;
        case State::Burning:
            fire_time += dt;
            if (inside(enemy)) {   // standing in it: armor cut on, and kept fresh
                if (armor_cut == 0) {
                    armor_cut = (int)std::lround(enemy.armor * rank_value(ARMOR_CUT, rank));
                    enemy.armor -= armor_cut;
                }
                cut_timer = LINGER;
            }
            while (ticks_done < TICKS && fire_time >= (ticks_done + 1) * TICK) {
                ticks_done++;
                tick_damage(ctx);
            }
            if (fire_time >= FIRE_DURATION) state = State::Idle;
            return;
        }
    }

    void on_draw(const AbilityContext& /*ctx*/) const override {
        if (state == State::Idle) return;
        unsigned char alpha = state == State::Burning ? 90 : 45;
        DrawCircleV(center, RADIUS, Color{140, 205, 255, alpha});
    }
};

// R (Fury of the Sands): after a 0.2 second cast, for 15 seconds Nasus is bigger (his ball grows),
// and gains bonus health (which he keeps afterwards), armor and magic resistance (which end with it).
// While it lasts his Siphoning Strike cooldown runs twice as fast, and an aura hits an enemy near him
// every 0.5 seconds for magic damage based on their maximum health (capped at 240 per second). The
// aura reaches farther the bigger he is and is drawn light purple. He casts it once the enemy is within ENGAGE_RANGE.
// TWEAK: no bonus attack range, only the bigger size (which reaches farther on its own).
class NasusR : public Ability {
    static constexpr float CAST_TIME = 0.2f;
    static constexpr float DURATION = 15.0f;
    static constexpr float ENGAGE_RANGE = 300.0f;      // pixels, center to center: cast when the enemy is this close
    static constexpr float TICK = 0.5f;
    static constexpr float TICK_CAP = 120.0f;          // 240 per second
    static constexpr float AURA_BASE_RADIUS = 150.0f;  // pixels (400 units)
    static constexpr float AURA_PER_SIZE_PERCENT = 0.3f;   // pixels per 1% bonus size (0.8 units)
    static constexpr float AP_PER_100 = 0.005f;        // extra max-health share per 100 ability power
    static constexpr float COOLDOWN[3] = {120, 100, 80};
    static constexpr float BONUS_HEALTH[3] = {300, 450, 600};
    static constexpr float BONUS_RESIST[3] = {40, 55, 70};
    static constexpr float BONUS_SIZE[3] = {0.30f, 0.35f, 0.40f};
    static constexpr float TICK_PERCENT[3] = {0.015f, 0.02f, 0.025f};   // of the target's max health

    enum class State { Idle, Casting, Empowered };
    State state = State::Idle;
    float timer = 0.0f;
    float aura_timer = 0.0f;
    int resist_bonus = 0;
    float size_applied = 0.0f;   // the size bonus this cast added

    float aura_radius() const { return AURA_BASE_RADIUS + AURA_PER_SIZE_PERCENT * rank_value(BONUS_SIZE, rank) * 100.0f; }

    void end_empowerment(Champion& self) {
        self.armor -= resist_bonus;
        self.magic_resist -= resist_bonus;
        resist_bonus = 0;
        self.size_bonus -= size_applied;  // back to normal size (the bonus health stays)
        size_applied = 0.0f;
        self.refresh_size();
        state = State::Idle;
    }

public:
    explicit NasusR(int r = 1) {
        rank = r;
        name = "Fury of the Sands";
        cooldown = rank_value(COOLDOWN, rank);
        mana_cost = 100.0f;
    }

    bool active() const override { return state == State::Empowered; }

    bool wants_to_cast(const AbilityContext& ctx) const override {
        return state == State::Idle && cooldown_timer <= 0.0f && ctx.enemy.health > 0 &&
               Vector2Distance(ctx.self.pos, ctx.enemy.pos) <= ENGAGE_RANGE;
    }

    void cast(const AbilityContext& /*ctx*/) override {
        state = State::Casting;
        timer = 0.0f;
    }

    void on_update(const AbilityContext& ctx, float dt) override {
        Champion& self = ctx.self;
        Champion& enemy = ctx.enemy;
        if (state == State::Casting) {
            timer += dt;
            if (timer < CAST_TIME) return;
            int bonus_health = (int)rank_value(BONUS_HEALTH, rank);
            self.max_health += bonus_health;   // kept after the duration
            self.health += bonus_health;
            resist_bonus = (int)rank_value(BONUS_RESIST, rank);
            self.armor += resist_bonus;
            self.magic_resist += resist_bonus;
            size_applied = rank_value(BONUS_SIZE, rank);
            self.size_bonus += size_applied;
            self.refresh_size();
            state = State::Empowered;
            timer = 0.0f;
            aura_timer = 0.0f;
        } else if (state == State::Empowered) {
            timer += dt;
            aura_timer += dt;
            while (aura_timer >= TICK) {
                aura_timer -= TICK;
                if (enemy.health > 0 && Vector2Distance(self.pos, enemy.pos) - enemy.radius <= aura_radius()) {
                    float pct = rank_value(TICK_PERCENT, rank) + AP_PER_100 * self.ability_power / 100.0f;
                    deal_damage(self, enemy, std::min(TICK_CAP, pct * enemy.max_health), DamageType::Magic);
                }
            }
            if (timer >= DURATION) end_empowerment(self);
        }
    }

    // a faint light purple disc for the aura's reach, with a brighter edge
    void on_draw(const AbilityContext& ctx) const override {
        if (state != State::Empowered) return;
        float r = aura_radius();   // measured from his center, like the hit check
        DrawCircleV(ctx.self.pos, r, Color{200, 160, 255, 35});
        DrawRing(ctx.self.pos, r - 2.0f, r, 0.0f, 360.0f, 90, Color{200, 160, 255, 150});
    }
};
