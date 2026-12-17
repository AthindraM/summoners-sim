#pragma once
#include <algorithm>
#include <cmath>
#include <string>
#include "ability.h"
#include "champion.h"
#include "combat.h"
#include "shapes.h"

// Values come from the League wiki's Mordekaiser page; arrays are indexed by rank (rank 1 first).
// Ranges, widths and radii are in pixels, scaled down from the game's units at about 0.37 pixels per
// unit. Mana is not a thing for him anyway (his resource is a shield).
//
// Like Darius's Apprehend, his Q and E (and the R cast) are aimed at where the enemy is when the cast
// starts and the aim stays locked, so an enemy that moves out of the way in the meantime is missed.
// They cast whenever they are off cooldown. Each one is drawn: a light gray shape for Q and E, a pale
// green ring for W, a faint green circle for the passive aura, and teal for R.

// Passive (Darkness Rise): every basic attack, Q or E that hits the enemy gives a stack for 4 seconds
// (refreshing, max 3). At 3 stacks he gains bonus movement speed (3% / 6% / 9% by level) and an aura
// around him hits the enemy every second for 5 (+30% AP) plus 1% (level 1) to 5% (level 18) of their
// maximum health as magic damage, for as long as the stacks last (the aura alone doesn't refresh them).
// His basic attacks also deal 40% AP bonus magic damage. The wiki doesn't say at which levels the speed
// tiers start (guessed: 1 / 7 / 13) or how the health share scales (guessed: linear).
class MordekaiserPassive : public Ability {
    static constexpr int   MAX_STACKS = 3;
    static constexpr float STACK_DURATION = 4.0f;
    static constexpr float AURA_RADIUS = 140.0f;           // pixels (375 units)
    static constexpr float AURA_BASE = 5.0f;               // per second
    static constexpr float AURA_AP_RATIO = 0.30f;
    static constexpr float HEALTH_SHARE_LEVEL_1 = 0.01f;   // of the target's max health, per second
    static constexpr float HEALTH_SHARE_LEVEL_18 = 0.05f;
    static constexpr float ON_HIT_AP_RATIO = 0.40f;
    static constexpr float MS_BONUS[3] = {0.03f, 0.06f, 0.09f};
    static int ms_tier(int level) { return level >= 13 ? 2 : level >= 7 ? 1 : 0; }

    int stacks = 0;
    float stack_timer = 0.0f;
    bool risen = false;       // Darkness Rise is on
    int ms_bonus = 0;         // movement speed currently added
    float owed = 0.0f;        // post-resistance aura damage not yet dealt (dealt in whole HP)

    void end_rise(Champion& self) {
        stacks = 0;
        stack_timer = 0.0f;
        owed = 0.0f;
        if (risen) {
            self.movement_speed -= ms_bonus;
            ms_bonus = 0;
            risen = false;
        }
    }

public:
    explicit MordekaiserPassive(int /*rank*/ = 1) { name = "Darkness Rise"; }

    bool active() const override { return risen; }
    int stack_count() const { return stacks; }
    std::string extra_status() const override { return "Darkness Rise: " + std::to_string(stacks) + "/" + std::to_string(MAX_STACKS); }

    void add_stack(Champion& self) {
        stacks = std::min(stacks + 1, MAX_STACKS);
        stack_timer = STACK_DURATION;
        if (stacks == MAX_STACKS && !risen) {
            risen = true;
            ms_bonus = (int)std::lround(self.def->movement_speed * MS_BONUS[ms_tier(self.level)]);
            self.movement_speed += ms_bonus;
        }
    }

    void on_basic_hit(const AbilityContext& ctx, int /*dmg*/) override {
        add_stack(ctx.self);
        if (ctx.self.ability_power > 0)   // the on-hit magic damage scales with AP (0 AP, no damage)
            deal_damage(ctx.self, ctx.enemy, ON_HIT_AP_RATIO * ctx.self.ability_power, DamageType::Magic);
    }

    void on_update(const AbilityContext& ctx, float dt) override {
        if (stacks == 0) return;
        Champion& self = ctx.self;
        Champion& enemy = ctx.enemy;
        stack_timer -= dt;
        if (stack_timer <= 0.0f) { end_rise(self); return; }
        if (!risen || enemy.health <= 0) return;
        if (Vector2Distance(self.pos, enemy.pos) - enemy.radius > AURA_RADIUS) return;   // out of the aura

        float t = (std::clamp(self.level, 1, MAX_LEVEL) - 1) / (float)(MAX_LEVEL - 1);
        float share = HEALTH_SHARE_LEVEL_1 + (HEALTH_SHARE_LEVEL_18 - HEALTH_SHARE_LEVEL_1) * t;
        float per_second = AURA_BASE + AURA_AP_RATIO * self.ability_power + share * enemy.max_health;
        float mult = damage_multiplier(enemy, DamageType::Magic, self.magic_pen);
        owed += per_second * dt * mult;
        int whole = (int)owed;
        if (whole > 0 && mult > 0.0f) {
            owed -= whole;
            deal_damage(self, enemy, whole / mult, DamageType::Magic);
        }
    }

    void on_draw(const AbilityContext& ctx) const override {
        if (!risen) return;
        DrawCircleV(ctx.self.pos, AURA_RADIUS, Color{60, 160, 110, 40});
    }
};

// Q (Obliterate): he stands still for a 0.5 second cast, then the mace strikes down in a line toward
// where the enemy was when the cast started. The line gets a little wider farther out (drawn a bit
// wider than the wiki's 90-150 units). Magic damage that is 30-50% bigger because only one enemy can be hit, and a
// Darkness Rise stack. The damage has a level part (0 at level 1 up to 63 at level 18, linear is my guess).
class MordekaiserQ : public Ability {
    static constexpr float CAST_TIME = 0.5f;
    static constexpr float LENGTH = 231.0f;            // pixels past his edge (625 units)
    static constexpr float NEAR_HALF_WIDTH = 21.0f;    // pixels, at the start
    static constexpr float FAR_HALF_WIDTH = 34.0f;     // pixels, at the end
    static constexpr float LINGER = 0.2f;              // seconds the line stays shown after the strike
    static constexpr float LEVEL_DAMAGE_MAX = 63.0f;
    static constexpr float BONUS_AD_RATIO = 1.20f;
    static constexpr float AP_RATIO = 0.70f;
    static constexpr float COOLDOWN[5] = {8, 7, 6, 5, 4};
    static constexpr float BASE_DAMAGE[5] = {80, 115, 150, 185, 220};
    static constexpr float ISOLATED_BONUS[5] = {0.30f, 0.35f, 0.40f, 0.45f, 0.50f};

    bool casting = false;
    float timer = 0.0f;
    float aim = 0.0f;          // radians, locked when the cast starts
    float linger = 0.0f;

    Trapezoid shape(const Champion& self) const {
        return Trapezoid{self.pos, Vector2{cosf(aim), sinf(aim)}, self.radius, LENGTH, NEAR_HALF_WIDTH, FAR_HALF_WIDTH};
    }

public:
    explicit MordekaiserQ(int r = 1) {
        rank = r;
        name = "Obliterate";
        cooldown = rank_value(COOLDOWN, rank);
        range = 1e9f;   // no target needed: it fires whenever it's off cooldown
    }

    bool active() const override { return casting; }

    void cast(const AbilityContext& ctx) override {
        Vector2 to_enemy = Vector2Subtract(ctx.enemy.pos, ctx.self.pos);
        aim = atan2f(to_enemy.y, to_enemy.x);
        casting = true;
        timer = 0.0f;
        ctx.self.stand_still++;
    }

    void on_update(const AbilityContext& ctx, float dt) override {
        if (linger > 0.0f) linger = std::max(0.0f, linger - dt);
        if (!casting) return;
        timer += dt;
        if (timer < CAST_TIME) return;
        casting = false;
        ctx.self.stand_still--;
        linger = LINGER;

        Champion& self = ctx.self;
        Champion& enemy = ctx.enemy;
        if (enemy.health <= 0 || !shape(self).touches(enemy.pos, enemy.radius)) return;   // missed
        float level_part = LEVEL_DAMAGE_MAX * (std::clamp(self.level, 1, MAX_LEVEL) - 1) / (float)(MAX_LEVEL - 1);
        float bonus_ad = (float)(self.attack_damage - self.base_attack_damage);
        float raw = level_part + rank_value(BASE_DAMAGE, rank) + BONUS_AD_RATIO * bonus_ad + AP_RATIO * self.ability_power;
        raw *= 1.0f + rank_value(ISOLATED_BONUS, rank);   // only one enemy exists, so it always hits an isolated one
        deal_damage(self, enemy, raw, DamageType::Magic);
        if (auto* p = dynamic_cast<MordekaiserPassive*>(self.abilities[Slot::P].get())) p->add_stack(self);
    }

    void on_draw(const AbilityContext& ctx) const override {
        if (!casting && linger <= 0.0f) return;
        shape(ctx.self).draw(Color{200, 200, 200, (unsigned char)(linger > 0.0f ? 130 : 80)});
    }
};

// W (Indestructible), without the recast. The passive part stores a Potential Shield: 45% of the damage
// he deals and 7.5% of the damage he takes before mitigation, up to 30% of his max health; it decays
// (8 per second at level 1 up to 25 at level 18, linear is my guess) once a second passes without
// fighting, but never below 5% of his max health while the ability is ready. Casting it turns the
// Potential Shield into a real shield for 4 seconds that doesn't decay (in the game it does). If it
// lasts the 4 seconds he heals for a share of what is left; if it is broken first there is nothing
// left, so no heal. A pale green ring shows the shield.
class MordekaiserW : public Ability {
    static constexpr float DURATION = 4.0f;
    static constexpr float STORE_DEALT = 0.45f;
    static constexpr float STORE_TAKEN = 0.075f;
    static constexpr float CAP_SHARE = 0.30f;          // of max health
    static constexpr float FLOOR_SHARE = 0.05f;        // of max health, while the ability is ready
    static constexpr float QUIET_BEFORE_DECAY = 1.0f;  // seconds without fighting
    static constexpr float DECAY_LEVEL_1 = 8.0f;       // potential shield lost per second
    static constexpr float DECAY_LEVEL_18 = 25.0f;
    static constexpr float COOLDOWN[5] = {12, 11, 10, 9, 8};
    static constexpr float HEAL_SHARE[5] = {0.35f, 0.375f, 0.40f, 0.425f, 0.45f};   // of the shield left

    float potential = 0.0f;       // the Potential Shield
    float quiet = 99.0f;          // seconds since he last dealt or took damage
    bool shielded = false;
    float timer = 0.0f;

public:
    explicit MordekaiserW(int r = 1) {
        rank = r;
        name = "Indestructible";
        cooldown = rank_value(COOLDOWN, rank);
        range = 1e9f;   // no target needed: it fires whenever it's off cooldown
    }

    bool active() const override { return shielded; }
    std::string extra_status() const override { return "Potential shield: " + std::to_string((int)std::lround(potential)); }

    void on_damage_dealt(const AbilityContext& ctx, int dealt) override {
        potential = std::min(potential + STORE_DEALT * dealt, CAP_SHARE * ctx.self.max_health);
        quiet = 0.0f;
    }

    void on_damage_received(const AbilityContext& ctx, int /*dealt*/, float raw) override {
        potential = std::min(potential + STORE_TAKEN * raw, CAP_SHARE * ctx.self.max_health);
        quiet = 0.0f;
    }

    void cast(const AbilityContext& ctx) override {
        int granted = (int)std::lround(potential);
        potential = 0.0f;
        ctx.self.shield += granted;
        shielded = true;
        timer = 0.0f;
    }

    void on_update(const AbilityContext& ctx, float dt) override {
        Champion& self = ctx.self;

        // the Potential Shield: decays when quiet, with a floor while the ability is ready
        quiet += dt;
        float floor_value = (cooldown_timer <= 0.0f && !shielded) ? FLOOR_SHARE * self.max_health : 0.0f;
        if (quiet >= QUIET_BEFORE_DECAY) {
            float t = (std::clamp(self.level, 1, MAX_LEVEL) - 1) / (float)(MAX_LEVEL - 1);
            potential -= (DECAY_LEVEL_1 + (DECAY_LEVEL_18 - DECAY_LEVEL_1) * t) * dt;
        }
        potential = std::clamp(std::max(potential, floor_value), 0.0f, CAP_SHARE * self.max_health);

        if (!shielded) return;
        timer += dt;
        if (self.shield <= 0) { shielded = false; return; }   // broken: nothing left, so no heal
        if (timer >= DURATION) {   // ran its course: heal for a share of what is left
            self.heal(rank_value(HEAL_SHARE, rank) * self.shield);
            self.shield = 0;
            shielded = false;
        }
    }

    void on_draw(const AbilityContext& ctx) const override {
        if (!shielded) return;
        float r = ctx.self.radius;
        DrawRing(ctx.self.pos, r + 3.0f, r + 7.0f, 0.0f, 360.0f, 64, Color{150, 220, 170, 220});
    }
};

// E (Death's Grasp): the passive is magic penetration. The active works like Darius's Apprehend: aimed
// where the enemy is when the cast starts (the aim stays locked), he stands still for a 0.25 second
// cast and the 0.5 seconds the claw then sits there, then an enemy touching the rectangle in front of him takes magic damage, gets a Darkness Rise
// stack, and is pulled all the way to him, airborne (unable to move, attack or cast) while it flies.
// The rectangle is 260 pixels long and 84 wide, starting at his edge.
class MordekaiserE : public Ability {
    static constexpr float CAST_TIME = 0.25f;
    static constexpr float DELAY = 0.5f;               // seconds the claw sits there before it hits
    static constexpr float LENGTH = 260.0f;            // pixels past his edge
    static constexpr float HALF_WIDTH = 42.0f;
    static constexpr float PULL_SPEED = 1600.0f;       // pixels per second
    static constexpr float LINGER = 0.2f;
    static constexpr float AP_RATIO = 0.45f;
    static constexpr float COOLDOWN[5] = {16, 14, 12, 10, 8};
    static constexpr float DAMAGE[5] = {60, 80, 100, 120, 140};
    static constexpr float MAGIC_PEN[5] = {0.05f, 0.075f, 0.10f, 0.125f, 0.15f};

    enum class State { Idle, Casting, Pulling };
    State state = State::Idle;
    float aim = 0.0f;
    float timer = 0.0f;
    float linger = 0.0f;
    bool pen_applied = false;

    Trapezoid shape(const Champion& self) const {
        return Trapezoid{self.pos, Vector2{cosf(aim), sinf(aim)}, self.radius, LENGTH, HALF_WIDTH, HALF_WIDTH};
    }

public:
    explicit MordekaiserE(int r = 1) {
        rank = r;
        name = "Death's Grasp";
        cooldown = rank_value(COOLDOWN, rank);
        range = 1e9f;   // no target needed: it fires whenever it's off cooldown
    }

    bool active() const override { return state != State::Idle; }

    void cast(const AbilityContext& ctx) override {
        Vector2 to_enemy = Vector2Subtract(ctx.enemy.pos, ctx.self.pos);
        aim = atan2f(to_enemy.y, to_enemy.x);
        state = State::Casting;
        timer = 0.0f;
        ctx.self.stand_still++;
    }

    void on_update(const AbilityContext& ctx, float dt) override {
        Champion& self = ctx.self;
        Champion& enemy = ctx.enemy;
        if (!pen_applied) {   // the passive part
            self.magic_pen += rank_value(MAGIC_PEN, rank);
            pen_applied = true;
        }
        if (linger > 0.0f) linger = std::max(0.0f, linger - dt);
        float touching = self.radius + enemy.radius;

        switch (state) {
        case State::Idle:
            return;
        case State::Casting: {
            timer += dt;
            if (timer < CAST_TIME + DELAY) return;
            self.stand_still--;
            linger = LINGER;
            state = State::Idle;
            if (enemy.health <= 0 || !shape(self).touches(enemy.pos, enemy.radius)) return;   // missed
            deal_damage(self, enemy, rank_value(DAMAGE, rank) + AP_RATIO * self.ability_power, DamageType::Magic);
            if (auto* p = dynamic_cast<MordekaiserPassive*>(self.abilities[Slot::P].get())) p->add_stack(self);
            float gap = Vector2Distance(self.pos, enemy.pos) - touching;
            if (gap > 0.0f) {
                enemy.apply_airborne(gap / PULL_SPEED + 0.05f);   // a step of slack so it lands touching him
                state = State::Pulling;
            }
            return;
        }
        case State::Pulling: {
            Vector2 to_self = Vector2Subtract(self.pos, enemy.pos);
            float dist = Vector2Length(to_self);
            float step = PULL_SPEED * dt;
            if (dist - step <= touching) {   // arrives this step
                if (dist > 0.001f) enemy.pos = Vector2Subtract(self.pos, Vector2Scale(to_self, touching / dist));
                state = State::Idle;
            } else {
                enemy.pos = Vector2Add(enemy.pos, Vector2Scale(to_self, step / dist));
            }
            return;
        }
        }
    }

    void on_draw(const AbilityContext& ctx) const override {
        if (state != State::Casting && linger <= 0.0f) return;
        bool claw_out = state == State::Casting && timer >= CAST_TIME;   // the claw is sitting there
        shape(ctx.self).draw(Color{200, 200, 200, (unsigned char)(linger > 0.0f ? 130 : claw_out ? 105 : 80)});
    }
};

// R (Realm of Death): cast when the enemy is in range. During the 0.5 second cast the enemy is slowed
// by 75%; if they are out of range when it ends it is cancelled without using the cooldown. Otherwise
// both are banished to the Death Realm for 7 seconds, which here means: a new arena with half the
// area of the real one (a square centered between them, kept inside the real arena) traps them both
// behind a teal border while the real arena's border fades to gray, he heals for 10% of their max health, and he steals 10% of their attack damage, ability power, max
// health, armor and magic resist for the duration (he gains what they lose; their max health can't
// drop below 1). He also grows 10% and they shrink 10%. Everything is given back when the realm ends,
// except the healing. The range is in pixels, center to center, scaled down from 650 units.
// (Not implemented: the attack speed theft, and the realm separating them from other units.)
class MordekaiserR : public Ability {
    static constexpr float CAST_TIME = 0.5f;
    static constexpr float REALM_DURATION = 7.0f;
    static constexpr float RANGE = 240.0f;
    static constexpr float SLOW_AMOUNT = 0.75f;
    static constexpr float STEAL = 0.10f;
    static constexpr float HEAL_SHARE = 0.10f;
    static constexpr float SIZE_CHANGE = 0.10f;
    static constexpr float REALM_SIDE = 0.70710678f;   // of the arena's width and height: half its area
    static constexpr int   SLOW_SOURCE = 7101;
    static constexpr float COOLDOWN[3] = {120, 110, 100};

    enum class State { Idle, Casting, Realm };
    State state = State::Idle;
    float timer = 0.0f;
    Rectangle realm{0, 0, 0, 0};
    int steal_ad = 0, steal_ap = 0, steal_armor = 0, steal_mr = 0, steal_hp = 0;

    bool in_range(const Champion& self, const Champion& enemy) const {
        return Vector2Distance(self.pos, enemy.pos) <= RANGE;
    }

    void enter_realm(Champion& self, Champion& enemy) {
        float target_max = (float)enemy.max_health;
        steal_ad = (int)std::lround(STEAL * enemy.attack_damage);
        steal_ap = (int)std::lround(STEAL * enemy.ability_power);
        steal_armor = (int)std::lround(STEAL * enemy.armor);
        steal_mr = (int)std::lround(STEAL * enemy.magic_resist);
        steal_hp = (int)std::lround(STEAL * enemy.max_health);

        enemy.attack_damage -= steal_ad;
        enemy.base_attack_damage -= steal_ad;   // their base AD drops, so their bonus AD is unchanged
        enemy.ability_power -= steal_ap;
        enemy.armor -= steal_armor;
        enemy.magic_resist -= steal_mr;
        enemy.max_health -= steal_hp;
        enemy.health = std::min(enemy.health, std::max(1, enemy.max_health));   // this never kills

        self.attack_damage += steal_ad;         // counts as bonus AD for him
        self.ability_power += steal_ap;
        self.armor += steal_armor;
        self.magic_resist += steal_mr;
        self.max_health += steal_hp;
        self.health += steal_hp;
        self.heal(HEAL_SHARE * target_max);

        self.size_bonus += SIZE_CHANGE;
        enemy.size_bonus -= SIZE_CHANGE;
        self.refresh_size();
        enemy.refresh_size();

        // the realm: a square with half the arena's area, centered between them and kept inside the arena
        const Rectangle& a = self.arena;
        float w = a.width * REALM_SIDE, h = a.height * REALM_SIDE;
        Vector2 mid = Vector2Lerp(self.pos, enemy.pos, 0.5f);
        realm = Rectangle{std::clamp(mid.x - w / 2.0f, a.x, a.x + a.width - w),
                          std::clamp(mid.y - h / 2.0f, a.y, a.y + a.height - h), w, h};
        state = State::Realm;
        timer = 0.0f;
    }

    void leave_realm(Champion& self, Champion& enemy) {
        enemy.attack_damage += steal_ad;
        enemy.base_attack_damage += steal_ad;
        enemy.ability_power += steal_ap;
        enemy.armor += steal_armor;
        enemy.magic_resist += steal_mr;
        enemy.max_health += steal_hp;

        self.attack_damage -= steal_ad;
        self.ability_power -= steal_ap;
        self.armor -= steal_armor;
        self.magic_resist -= steal_mr;
        self.max_health -= steal_hp;
        self.health = std::min(self.health, self.max_health);

        self.size_bonus -= SIZE_CHANGE;
        enemy.size_bonus += SIZE_CHANGE;
        self.refresh_size();
        enemy.refresh_size();
        steal_ad = steal_ap = steal_armor = steal_mr = steal_hp = 0;
        state = State::Idle;
    }

public:
    explicit MordekaiserR(int r = 1) {
        rank = r;
        name = "Realm of Death";
        cooldown = rank_value(COOLDOWN, rank);
    }

    bool active() const override { return state != State::Idle; }
    bool arena_override(Rectangle& out) const override {
        if (state != State::Realm) return false;
        out = realm;
        return true;
    }

    bool wants_to_cast(const AbilityContext& ctx) const override {
        return state == State::Idle && cooldown_timer <= 0.0f && ctx.enemy.health > 0 && in_range(ctx.self, ctx.enemy);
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
            if (enemy.health <= 0 || !in_range(self, enemy)) {   // target got away: cancelled, no cooldown
                state = State::Idle;
                cooldown_timer = 0.0f;
                return;
            }
            enemy.apply_slow(SLOW_AMOUNT, 0.05f, SLOW_SOURCE);   // refreshed through the cast, then it fades
            if (timer >= CAST_TIME) enter_realm(self, enemy);
        } else if (state == State::Realm) {
            timer += dt;
            if (timer >= REALM_DURATION || enemy.health <= 0) leave_realm(self, enemy);
        }
    }

    void on_draw(const AbilityContext& ctx) const override {
        if (state != State::Casting) return;
        DrawLineEx(ctx.self.pos, ctx.enemy.pos, 3.0f, Color{0, 190, 170, 160});   // teal link to the target
    }
};
