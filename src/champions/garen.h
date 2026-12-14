#pragma once
#include <algorithm>
#include <cmath>
#include "ability.h"
#include "champion.h"
#include "combat.h"

// Values below come from the League wiki; arrays are indexed by rank (rank 1 first).

// Passive (Perseverance): after 8 seconds of not taking damage, gain extra health regen equal to
// 1.5% (level 1) up to 10.1% (level 18) of max HP every 5 seconds. The bonus is added to the
// champion's health_regen stat (also HP per 5 seconds), so it shows in the stats panel, and removed
// when he takes damage.
class GarenPassive : public Ability {
    static constexpr float DELAY = 8.0f;           // seconds without damage before it kicks in
    static constexpr float PCT_LEVEL_1 = 0.015f;   // of max HP, per 5 seconds (like health_regen itself)
    static constexpr float PCT_LEVEL_18 = 0.101f;
    float since_damage = 0.0f;
    float bonus = 0.0f;                            // amount currently added to health_regen (0 = inactive)

    static float regen_pct(int level) {           // fraction of max HP per 5 seconds, linear in level
        float t = (std::clamp(level, 1, MAX_LEVEL) - 1) / (float)(MAX_LEVEL - 1);
        return PCT_LEVEL_1 + (PCT_LEVEL_18 - PCT_LEVEL_1) * t;
    }

public:
    explicit GarenPassive(int /*rank*/ = 1) { name = "Perseverance"; }

    bool active() const override { return bonus != 0.0f; }

    void on_update(const AbilityContext& ctx, float dt) override {
        since_damage += dt;
        cooldown_timer = std::max(0.0f, DELAY - since_damage);   // seconds until it kicks in (shown in the panel)
        if (bonus == 0.0f && since_damage >= DELAY) {
            bonus = ctx.self.max_health * regen_pct(ctx.self.level);
            ctx.self.health_regen += bonus;
        }
    }

    void on_damage_taken(const AbilityContext& ctx, int dmg) override {
        if (dmg <= 0) return;
        since_damage = 0.0f;
        cooldown_timer = DELAY;
        ctx.self.health_regen -= bonus;
        bonus = 0.0f;
    }
};

// Q (Decisive Strike): cast automatically whenever it's off cooldown. Cleanses his slows, resets his
// basic attack timer, and gives 35% bonus movement speed for a few seconds. His next basic attack
// within 4.5 seconds deals bonus physical damage and silences the target for 1.5 seconds. The
// 8 second cooldown only starts counting once the empowerment ends (the attack lands or the 4.5
// seconds run out). The speed bonus is added to the movement_speed stat, so it shows in the panel.
// (Not implemented: the lunge and the uncancellable windup.)
class GarenQ : public Ability {
    static constexpr float MS_BONUS_PCT = 0.35f;     // of his base movement speed
    static constexpr float EMPOWER_WINDOW = 4.5f;    // seconds to land the empowered attack
    static constexpr float SILENCE_DURATION = 1.5f;
    static constexpr float BONUS_AD_RATIO = 0.50f;   // of his total attack damage
    static constexpr float MS_DURATION[5] = {1.4f, 1.95f, 2.5f, 3.05f, 3.6f};
    static constexpr float BONUS_DAMAGE[5] = {30, 60, 90, 120, 150};

    float speed_timer = 0.0f;
    float empower_timer = 0.0f;
    int speed_bonus = 0;                             // amount currently added to movement_speed

    void end_speed(Champion& self) {
        self.movement_speed -= speed_bonus;
        speed_bonus = 0;
        speed_timer = 0.0f;
    }

public:
    explicit GarenQ(int r = 1) {
        rank = r;
        name = "Decisive Strike";
        cooldown = 8.0f;
        range = 1e9f;   // no target needed: it fires whenever it's off cooldown
    }

    bool active() const override { return speed_timer > 0.0f || empower_timer > 0.0f; }

    void cast(const AbilityContext& ctx) override {
        Champion& self = ctx.self;
        if (speed_bonus != 0) end_speed(self);
        self.cleanse_slows();
        self.attack_timer = 0.0f;   // resets his basic attack timer
        speed_bonus = (int)std::lround(self.def->movement_speed * MS_BONUS_PCT);
        self.movement_speed += speed_bonus;
        speed_timer = rank_value(MS_DURATION, rank);
        empower_timer = EMPOWER_WINDOW;
    }

    void on_update(const AbilityContext& ctx, float dt) override {
        if (speed_timer > 0.0f) {
            speed_timer -= dt;
            if (speed_timer <= 0.0f) end_speed(ctx.self);
        }
        empower_timer = std::max(0.0f, empower_timer - dt);
        // The framework starts the cooldown at the cast; hold it full until the empowerment ends.
        if (empower_timer > 0.0f) cooldown_timer = cooldown;
    }

    void on_basic_hit(const AbilityContext& ctx, int /*dmg*/) override {
        if (empower_timer <= 0.0f) return;
        empower_timer = 0.0f;   // the empowerment is used up by this attack
        deal_damage(ctx.self, ctx.enemy, rank_value(BONUS_DAMAGE, rank) + BONUS_AD_RATIO * ctx.self.attack_damage,
                    DamageType::Physical);
        ctx.enemy.apply_silence(ctx.enemy.cc_duration(SILENCE_DURATION));
    }
};

// W (Courage): cast automatically whenever it's off cooldown (counted from the cast). For 4 seconds
// Garen takes less damage, and for the first 0.75 seconds he also has a shield (+18% bonus health)
// and 60% tenacity (crowd control on him lasts 60% shorter). A tiny yellow ring is drawn around him
// while the damage reduction lasts.
// (Not implemented: the Courage stacks from kills, which were left out on purpose.)
class GarenW : public Ability {
    static constexpr float DURATION = 4.0f;               // seconds of damage reduction
    static constexpr float SHIELD_DURATION = 0.75f;       // seconds the shield lasts
    static constexpr float TENACITY = 0.60f;              // while the shield window lasts
    static constexpr float SHIELD_BONUS_HEALTH_RATIO = 0.18f;
    static constexpr float COOLDOWN[5] = {22, 19.5f, 17, 14.5f, 12};
    static constexpr float DAMAGE_REDUCTION[5] = {0.25f, 0.29f, 0.33f, 0.37f, 0.41f};
    static constexpr float SHIELD_BASE[5] = {65, 85, 105, 125, 145};

    float reduction = 0.0f;       // damage reduction this cast added (so it removes exactly that)
    float timer = 0.0f;           // seconds of damage reduction left
    float shield_timer = 0.0f;    // seconds of shield left
    int shield_granted = 0;

    void end_shield(Champion& self) {
        self.shield = std::max(0, self.shield - shield_granted);   // whatever wasn't absorbed
        shield_granted = 0;
        self.tenacity -= TENACITY;
        shield_timer = 0.0f;
    }

    void end_effect(Champion& self) {
        self.damage_reduction -= reduction;
        timer = 0.0f;
    }

public:
    explicit GarenW(int r = 1) {
        rank = r;
        name = "Courage";
        cooldown = rank_value(COOLDOWN, rank);
        range = 1e9f;   // no target needed: it fires whenever it's off cooldown
    }

    bool active() const override { return timer > 0.0f; }

    void cast(const AbilityContext& ctx) override {
        Champion& self = ctx.self;
        if (shield_timer > 0.0f) end_shield(self);
        if (timer > 0.0f) end_effect(self);

        reduction = rank_value(DAMAGE_REDUCTION, rank);
        self.damage_reduction += reduction;
        float bonus_health = (float)(self.max_health - self.base_max_health);   // 0 until something adds max HP
        shield_granted = (int)std::lround(rank_value(SHIELD_BASE, rank) + SHIELD_BONUS_HEALTH_RATIO * bonus_health);
        self.shield += shield_granted;
        self.tenacity += TENACITY;
        timer = DURATION;
        shield_timer = SHIELD_DURATION;
    }

    void on_update(const AbilityContext& ctx, float dt) override {
        if (shield_timer > 0.0f) {
            shield_timer -= dt;
            if (shield_timer <= 0.0f) end_shield(ctx.self);
        }
        if (timer > 0.0f) {
            timer -= dt;
            if (timer <= 0.0f) end_effect(ctx.self);
        }
    }

    void on_draw(const AbilityContext& ctx) const override {
        if (timer <= 0.0f) return;
        float r = ctx.self.radius;
        DrawRing(ctx.self.pos, r + 2.0f, r + 6.0f, 0.0f, 360.0f, 64, YELLOW);
    }
};

// E (Judgment): cast automatically whenever it's off cooldown (counted from the cast). For 3 seconds
// Garen spins his sword 7 times and hits the enemy for physical damage per spin if they are inside the
// circle (25% increased damage against the nearest enemy hit, which is always the enemy here). He can
// still basic attack, and it can't be ended early. Every spin that hits gives the enemy 25% less armor
// (starting with that same spin), refreshed to 6 seconds by each hit. The armor loss is taken off the
// enemy's armor stat, so the stats panel shows it. A faded yellow circle is drawn around Garen while
// it lasts.
// (Not implemented: ghosting, extra spins from attack speed, and the early recast.)
class GarenE : public Ability {
    static constexpr float DURATION = 3.0f;           // seconds
    static constexpr int   SPINS = 7;                 // over the whole duration
    static constexpr float NEAREST_ENEMY_MULT = 1.25f;
    static constexpr float RADIUS = 120.0f;           // pixels: size of the circle and of the hit zone
    static constexpr float ARMOR_CUT = 0.25f;         // fraction of the enemy's armor
    static constexpr float ARMOR_CUT_DURATION = 6.0f; // seconds
    static constexpr float COOLDOWN[5] = {9, 8.25f, 7.5f, 6.75f, 6};
    static constexpr float BASE_DAMAGE[5] = {4, 7, 10, 13, 16};          // per spin
    static constexpr float AD_RATIO[5] = {0.40f, 0.43f, 0.46f, 0.49f, 0.52f};   // of his total attack damage

    bool spinning = false;
    float spin_time = 0.0f;
    int spins_done = 0;
    int armor_cut = 0;             // armor currently taken off the enemy (0 = none)
    float armor_cut_timer = 0.0f;

    void spin(const AbilityContext& ctx) {
        Champion& self = ctx.self;
        Champion& enemy = ctx.enemy;
        if (enemy.health <= 0) return;
        if (Vector2Distance(self.pos, enemy.pos) - enemy.radius > RADIUS) return;   // outside the circle

        // every hit cuts the enemy's armor (before this spin's damage) or refreshes the cut
        if (armor_cut == 0) {
            armor_cut = (int)std::lround(enemy.armor * ARMOR_CUT);
            enemy.armor -= armor_cut;
        }
        armor_cut_timer = ARMOR_CUT_DURATION;

        float raw = (rank_value(BASE_DAMAGE, rank) + rank_value(AD_RATIO, rank) * self.attack_damage) * NEAREST_ENEMY_MULT;
        deal_damage(self, enemy, raw, DamageType::Physical);
    }

public:
    explicit GarenE(int r = 1) {
        rank = r;
        name = "Judgment";
        cooldown = rank_value(COOLDOWN, rank);
        range = 1e9f;   // no target needed: it fires whenever it's off cooldown
    }

    bool active() const override { return spinning; }

    void cast(const AbilityContext& /*ctx*/) override {
        spinning = true;
        spin_time = 0.0f;
        spins_done = 0;
    }

    void on_update(const AbilityContext& ctx, float dt) override {
        // the armor cut wears off even after the spin is over
        if (armor_cut_timer > 0.0f) {
            armor_cut_timer -= dt;
            if (armor_cut_timer <= 0.0f) {
                ctx.enemy.armor += armor_cut;
                armor_cut = 0;
                armor_cut_timer = 0.0f;
            }
        }

        if (!spinning) return;
        spin_time += dt;
        while (spins_done < SPINS && spin_time >= (spins_done + 1) * (DURATION / SPINS)) {
            spins_done++;
            spin(ctx);
        }
        if (spin_time >= DURATION) {
            while (spins_done < SPINS) { spins_done++; spin(ctx); }   // float slack: never skip the last spin
            spinning = false;
        }
    }

    void on_draw(const AbilityContext& ctx) const override {
        if (!spinning) return;
        DrawCircleV(ctx.self.pos, RADIUS, Color{255, 215, 0, 60});
    }
};

// R (Demacian Justice): a short cast, then true damage to the enemy plus a share of their missing
// health. By default he only casts it when it would kill (like a player holding the execute), as long
// as the enemy is in range; set ONLY_WHEN_LETHAL to false to cast it the moment it is ready and in
// range. If the enemy leaves range during the cast it is cancelled without using the cooldown.
// The range is in pixels, center to center, scaled down from the game's 400 units.
// (Not implemented: the reveal.)
class GarenR : public Ability {
    static constexpr bool ONLY_WHEN_LETHAL = true;
    static constexpr float CAST_TIME = 0.435f;
    static constexpr float RANGE = 150.0f;
    static constexpr float COOLDOWN[3] = {120, 100, 80};
    static constexpr float BASE_DAMAGE[3] = {125, 200, 275};              // true damage
    static constexpr float MISSING_HEALTH[3] = {0.25f, 0.30f, 0.35f};     // of the target's missing health

    bool casting = false;
    float cast_timer = 0.0f;

    bool in_range(const Champion& self, const Champion& enemy) const {
        return Vector2Distance(self.pos, enemy.pos) <= RANGE;
    }
    float raw_damage(const Champion& enemy) const {
        return rank_value(BASE_DAMAGE, rank) + rank_value(MISSING_HEALTH, rank) * (enemy.max_health - enemy.health);
    }

public:
    explicit GarenR(int r = 1) {
        rank = r;
        name = "Demacian Justice";
        cooldown = rank_value(COOLDOWN, rank);
    }

    bool active() const override { return casting; }

    bool wants_to_cast(const AbilityContext& ctx) const override {
        const Champion& enemy = ctx.enemy;
        if (casting || cooldown_timer > 0.0f || enemy.health <= 0 || !in_range(ctx.self, enemy)) return false;
        if (!ONLY_WHEN_LETHAL) return true;
        float dealt = raw_damage(enemy) * damage_multiplier(enemy, DamageType::True);
        return dealt >= enemy.health + enemy.shield;   // shields soak true damage too
    }

    void cast(const AbilityContext& /*ctx*/) override {
        casting = true;
        cast_timer = 0.0f;
    }

    void on_update(const AbilityContext& ctx, float dt) override {
        if (!casting) return;
        cast_timer += dt;
        if (ctx.enemy.health <= 0 || !in_range(ctx.self, ctx.enemy)) {   // target got away: cancelled, no cooldown
            casting = false;
            cooldown_timer = 0.0f;
            return;
        }
        if (cast_timer >= CAST_TIME) {
            casting = false;
            deal_damage(ctx.self, ctx.enemy, raw_damage(ctx.enemy), DamageType::True);
        }
    }
};
