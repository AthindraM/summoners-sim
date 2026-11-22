#pragma once
#include <algorithm>
#include <cmath>
#include "ability.h"
#include "champion.h"
#include "combat.h"

// Passive (Perseverance): after 8 seconds of not taking damage, gain an additional
// 1.5% max HP of health regen (per second). The bonus is added to the champion's
// health_regen stat, so it shows in the stats panel, and removed when he takes damage.
class GarenPassive : public Ability {
    static constexpr float DELAY = 8.0f;        // seconds without damage before it kicks in
    static constexpr float REGEN_PCT = 0.015f;  // fraction of max HP, as HP per second
    float since_damage = 0.0f;
    float bonus = 0.0f;                         // amount currently added to health_regen (0 = inactive)

public:
    GarenPassive() { name = "Perseverance"; }

    bool active() const override { return bonus != 0.0f; }

    void on_update(const AbilityContext& ctx, float dt) override {
        since_damage += dt;
        cooldown_timer = std::max(0.0f, DELAY - since_damage);   // seconds until it kicks in (shown in the panel)
        if (bonus == 0.0f && since_damage >= DELAY) {
            bonus = ctx.self.max_health * REGEN_PCT;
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

// Q (Decisive Strike): cast automatically whenever it's off cooldown. Gain 35% bonus movement
// speed for 1.4 seconds, and the next basic attack within 4.5 seconds deals an extra 30 (+50% AD)
// physical damage. The 8 second cooldown only starts counting once the empowerment ends (the
// attack lands or the 4.5 seconds run out). The speed bonus is added to the movement_speed
// stat, so it shows in the panel.
// (Not implemented yet: the lunge, the 1.5s silence, cleansing slows, resetting the attack timer.)
class GarenQ : public Ability {
    static constexpr float MS_BONUS_PCT = 0.35f;     // of his base movement speed
    static constexpr float MS_DURATION = 1.4f;       // seconds
    static constexpr float EMPOWER_WINDOW = 4.5f;    // seconds to land the empowered attack
    static constexpr float BONUS_DAMAGE = 30.0f;
    static constexpr float BONUS_AD_RATIO = 0.50f;   // of his total attack damage

    float speed_timer = 0.0f;
    float empower_timer = 0.0f;
    int speed_bonus = 0;                             // amount currently added to movement_speed

    void end_speed(Champion& self) {
        self.movement_speed -= speed_bonus;
        speed_bonus = 0;
        speed_timer = 0.0f;
    }

public:
    GarenQ() {
        name = "Decisive Strike";
        cooldown = 8.0f;
        range = 1e9f;   // no target needed: it fires whenever it's off cooldown
    }

    bool active() const override { return speed_timer > 0.0f || empower_timer > 0.0f; }

    void cast(const AbilityContext& ctx) override {
        if (speed_bonus != 0) end_speed(ctx.self);
        speed_bonus = (int)std::lround(ctx.self.def->movement_speed * MS_BONUS_PCT);
        ctx.self.movement_speed += speed_bonus;
        speed_timer = MS_DURATION;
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
        deal_damage(ctx.self, ctx.enemy, BONUS_DAMAGE + BONUS_AD_RATIO * ctx.self.attack_damage,
                    DamageType::Physical);
    }
};

// W (Courage): cast automatically whenever it's off cooldown (22 seconds, counted from the cast).
// For 4 seconds Garen takes 25% less damage, and for the first 0.75 seconds he also has a shield of
// 65 (+18% bonus health) and 60% tenacity (crowd control on him lasts 60% shorter). A tiny yellow
// ring is drawn around him while the damage reduction lasts.
// (Not implemented: the Courage stacks from kills, which were left out on purpose.)
class GarenW : public Ability {
    static constexpr float DURATION = 4.0f;               // seconds of damage reduction
    static constexpr float SHIELD_DURATION = 0.75f;       // seconds the shield lasts
    static constexpr float DAMAGE_REDUCTION = 0.25f;
    static constexpr float TENACITY = 0.60f;               // while the shield window lasts
    static constexpr float SHIELD_BASE = 65.0f;
    static constexpr float SHIELD_BONUS_HEALTH_RATIO = 0.18f;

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
        self.damage_reduction -= DAMAGE_REDUCTION;
        timer = 0.0f;
    }

public:
    GarenW() {
        name = "Courage";
        cooldown = 22.0f;
        range = 1e9f;   // no target needed: it fires whenever it's off cooldown
    }

    bool active() const override { return timer > 0.0f; }

    void cast(const AbilityContext& ctx) override {
        Champion& self = ctx.self;
        if (shield_timer > 0.0f) end_shield(self);
        if (timer > 0.0f) end_effect(self);

        self.damage_reduction += DAMAGE_REDUCTION;
        float bonus_health = (float)(self.max_health - self.base_max_health);   // 0 until something adds max HP
        shield_granted = (int)std::lround(SHIELD_BASE + SHIELD_BONUS_HEALTH_RATIO * bonus_health);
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

// E (Judgment): cast automatically whenever it's off cooldown (9 seconds, counted from the cast).
// For 3 seconds Garen spins his sword 7 times and hits the enemy for 4 (+40% AD) physical damage per
// spin if they are inside the circle (25% increased damage against the nearest enemy hit, which is
// always the enemy here: 5 (+50% AD)). He can still basic attack, and it can't be ended early.
// Every spin that hits gives the enemy 25% less armor (starting with that same spin), refreshed to
// 6 seconds by each hit. The armor loss is taken off the enemy's armor stat, so the stats panel
// shows it. A faded yellow circle is drawn around Garen while it lasts.
// (Not implemented: ghosting, extra spins from attack speed, and the early recast.)
class GarenE : public Ability {
    static constexpr float DURATION = 3.0f;           // seconds
    static constexpr int   SPINS = 7;                 // over the whole duration
    static constexpr float BASE_DAMAGE = 4.0f;        // per spin
    static constexpr float AD_RATIO = 0.40f;          // of his total attack damage
    static constexpr float NEAREST_ENEMY_MULT = 1.25f;
    static constexpr float RADIUS = 120.0f;           // pixels: size of the circle and of the hit zone
    static constexpr float ARMOR_CUT = 0.25f;         // fraction of the enemy's armor
    static constexpr float ARMOR_CUT_DURATION = 6.0f; // seconds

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

        float raw = (BASE_DAMAGE + AD_RATIO * self.attack_damage) * NEAREST_ENEMY_MULT;
        deal_damage(self, enemy, raw, DamageType::Physical);
    }

public:
    GarenE() {
        name = "Judgment";
        cooldown = 9.0f;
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
