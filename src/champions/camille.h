#pragma once
#include <algorithm>
#include <cmath>
#include <string>
#include "ability.h"
#include "champion.h"
#include "combat.h"

// Values come from the League wiki's Camille page; arrays are indexed by rank (rank 1 first).
// Ranges and radii are in pixels, scaled down from the game's units at about 0.37 pixels per unit.
// Mana costs: Q 25 (the recast is free), W 50 / 55 / 60 / 65 / 70, E 70, R 100. Every ability casts on its own, as soon as it is ready and makes sense.

// Passive (Adaptive Defenses): when a basic attack lands while it is ready, Camille gets a shield of
// 10% / 15% / 20% of her max health (levels 1 / 7 / 13: the wiki doesn't give the levels) for 2
// seconds. It blocks only physical damage (orange) or only magic damage (purple): whichever type
// would hurt her more, judged by what the enemy has dealt this fight (before mitigation) and her
// current armor and magic resist. Physical when the enemy hasn't dealt anything yet. The cooldown
// (14 / 11 / 8 seconds, same levels) starts when the shield expires or breaks. A ring in the
// shield's color is drawn around her while it lasts.
class CamillePassive : public Ability {
    static constexpr float DURATION = 2.0f;
    static constexpr float SHIELD_SHARE[3] = {0.10f, 0.15f, 0.20f};   // of her max health
    static constexpr float COOLDOWN[3] = {14, 11, 8};
    static int tier(int level) { return level >= 13 ? 2 : level >= 7 ? 1 : 0; }

    bool shielded = false;
    bool magic = false;      // which type the current shield blocks
    float timer = 0.0f;

    int& my_shield(Champion& self) const { return magic ? self.magic_shield : self.physical_shield; }

    void end_shield(Champion& self) {
        my_shield(self) = 0;
        shielded = false;
        cooldown_timer = COOLDOWN[tier(self.level)];   // the cooldown starts now
    }

public:
    explicit CamillePassive(int /*rank*/ = 1) { name = "Adaptive Defenses"; }

    bool active() const override { return shielded; }

    void on_basic_hit(const AbilityContext& ctx, int /*dmg*/) override {
        if (shielded || cooldown_timer > 0.0f) return;
        Champion& self = ctx.self;
        const Champion& enemy = ctx.enemy;
        float physical_threat = enemy.physical_dealt_raw * damage_multiplier(self, DamageType::Physical, enemy.armor_pen);
        float magic_threat = enemy.magic_dealt_raw * damage_multiplier(self, DamageType::Magic, enemy.magic_pen);
        magic = magic_threat > physical_threat;
        my_shield(self) = (int)std::lround(SHIELD_SHARE[tier(self.level)] * self.max_health);
        shielded = true;
        timer = DURATION;
    }

    void on_update(const AbilityContext& ctx, float dt) override {
        if (!shielded) return;
        timer -= dt;
        if (timer <= 0.0f || my_shield(ctx.self) <= 0) end_shield(ctx.self);
    }

    void on_draw(const AbilityContext& ctx) const override {
        if (!shielded) return;
        float r = ctx.self.radius;
        DrawRing(ctx.self.pos, r + 3.0f, r + 7.0f, 0.0f, 360.0f, 64, magic ? SHIELD_MAGIC_COLOR : SHIELD_PHYSICAL_COLOR);
    }
};

// Q (Precision Protocol): cast whenever it's off cooldown. Her next basic attack within 4 seconds deals
// bonus physical damage (20-40% AD), and she moves 25-45% faster for 1 second. 1.5 seconds after that
// attack lands she recasts it (free, no cooldown needed): the next attack within 4 seconds gets double
// the bonus (40-80% AD) and part of the whole attack becomes true damage: 40% at level 1 up to 100% at
// level 18 (the wiki gives only the ends; linear is my guess). Both casts reset her attack timer, and
// the cooldown starts again from the recast. A small light ring marks the empowered attack (brighter
// for the second one). (Not implemented: the +50 range.)
class CamilleQ : public Ability {
    static constexpr float EMPOWER_WINDOW = 4.0f;
    static constexpr float SPEED_DURATION = 1.0f;
    static constexpr float RECAST_AFTER = 1.5f;        // seconds after the first empowered attack
    static constexpr float TRUE_SHARE_LEVEL_1 = 0.40f;
    static constexpr float TRUE_SHARE_LEVEL_18 = 1.00f;
    static constexpr float COOLDOWN[5] = {9, 8, 7, 6, 5};
    static constexpr float BONUS_AD[5] = {0.20f, 0.25f, 0.30f, 0.35f, 0.40f};   // doubled on the recast
    static constexpr float MOVE_SPEED[5] = {0.25f, 0.30f, 0.35f, 0.40f, 0.45f};

    enum class Stage { Idle, First, WaitRecast, Second };
    Stage stage = Stage::Idle;
    float timer = 0.0f;
    float speed_timer = 0.0f;
    int speed_bonus = 0;

    float true_share(int level) const {
        float t = (std::clamp(level, 1, MAX_LEVEL) - 1) / (float)(MAX_LEVEL - 1);
        return TRUE_SHARE_LEVEL_1 + (TRUE_SHARE_LEVEL_18 - TRUE_SHARE_LEVEL_1) * t;
    }

    void empower(Champion& self, Stage s) {
        stage = s;
        timer = EMPOWER_WINDOW;
        self.attack_timer = 0.0f;   // resets her basic attack timer
        if (speed_timer <= 0.0f) {
            speed_bonus = (int)std::lround(self.def->movement_speed * rank_value(MOVE_SPEED, rank));
            self.movement_speed += speed_bonus;
        }
        speed_timer = SPEED_DURATION;
        self.basic_true_share = s == Stage::Second ? true_share(self.level) : 0.0f;
    }

public:
    explicit CamilleQ(int r = 1) {
        rank = r;
        name = "Precision Protocol";
        cooldown = rank_value(COOLDOWN, rank);
        mana_cost = 25.0f;
        range = 1e9f;   // no target needed: it fires whenever it's off cooldown
    }

    bool active() const override { return stage != Stage::Idle; }
    float cost() const override { return stage == Stage::WaitRecast ? 0.0f : mana_cost; }   // the recast is free

    bool wants_to_cast(const AbilityContext& /*ctx*/) const override {
        if (stage == Stage::WaitRecast) return timer <= 0.0f;      // the recast: free, ignores the cooldown
        return stage == Stage::Idle && cooldown_timer <= 0.0f;
    }

    // tick_abilities puts it on cooldown after each cast, so the cooldown runs from the latest cast
    void cast(const AbilityContext& ctx) override {
        empower(ctx.self, stage == Stage::WaitRecast ? Stage::Second : Stage::First);
    }

    void on_basic_hit(const AbilityContext& ctx, int /*dmg*/) override {
        if (stage != Stage::First && stage != Stage::Second) return;
        Champion& self = ctx.self;
        float multiplier = stage == Stage::Second ? 2.0f : 1.0f;
        float bonus = multiplier * rank_value(BONUS_AD, rank) * self.attack_damage;
        float share = self.basic_true_share;
        if (share > 0.0f) deal_damage(self, ctx.enemy, share * bonus, DamageType::True);
        if (share < 1.0f) deal_damage(self, ctx.enemy, (1.0f - share) * bonus, DamageType::Physical);
        self.basic_true_share = 0.0f;
        if (stage == Stage::First) { stage = Stage::WaitRecast; timer = RECAST_AFTER; }
        else stage = Stage::Idle;
    }

    void on_update(const AbilityContext& ctx, float dt) override {
        Champion& self = ctx.self;
        if (speed_timer > 0.0f) {
            speed_timer -= dt;
            if (speed_timer <= 0.0f) { self.movement_speed -= speed_bonus; speed_bonus = 0; }
        }
        if (stage == Stage::Idle) return;
        timer -= dt;
        if ((stage == Stage::First || stage == Stage::Second) && timer <= 0.0f) {   // the attack never came
            stage = Stage::Idle;
            self.basic_true_share = 0.0f;
        }
    }

    void on_draw(const AbilityContext& ctx) const override {
        if (stage != Stage::First && stage != Stage::Second) return;
        float r = ctx.self.radius;
        unsigned char alpha = stage == Stage::Second ? 230 : 140;
        DrawRing(ctx.self.pos, r + 9.0f, r + 12.0f, 0.0f, 360.0f, 64, Color{230, 230, 240, alpha});
    }
};

// W (Tactical Sweep): cast when the enemy is within the cone's reach. Aimed where the enemy is at that
// moment (the aim stays locked, but the cone moves with her). She charges for 1.1 seconds, unable to
// basic attack, then sweeps a 70 degree cone reaching 240 pixels past her edge (650 units). An enemy
// touching any part of it takes physical damage plus the outer edge's bonus physical damage (a share
// of their max health), is slowed by 80% fading to nothing over 2 seconds, and Camille heals for all
// the bonus damage dealt. (In the game only the outer half gives the bonus, slow and heal.) Drawn
// light blue-gray; it brightens for a moment after the sweep.
class CamilleW : public Ability {
    static constexpr float CHARGE_TIME = 1.1f;
    static constexpr float OUTER = 240.0f;             // pixels past her edge
    static constexpr float CONE_DEG = 70.0f;
    static constexpr float LINGER = 0.2f;
    static constexpr float SLOW_AMOUNT = 0.80f;
    static constexpr float SLOW_DURATION = 2.0f;
    static constexpr int   SLOW_SOURCE = 7201;
    static constexpr float BONUS_AD_RATIO = 0.60f;
    static constexpr float HEALTH_PER_100_BONUS_AD = 0.025f;
    static constexpr float COOLDOWN[5] = {12, 11.5f, 11, 10.5f, 10};
    static constexpr float DAMAGE[5] = {60, 85, 110, 135, 160};
    static constexpr float HEALTH_SHARE[5] = {0.07f, 0.075f, 0.08f, 0.085f, 0.09f};   // of max health

    bool charging = false;
    float timer = 0.0f;
    float aim = 0.0f;
    float linger = 0.0f;
    float slow_timer = 0.0f;   // seconds left of the fading slow

    // Is any part of the enemy in the cone, out to `reach` past her edge?
    bool in_cone(const Champion& self, const Champion& enemy, float reach) const {
        Vector2 d = Vector2Subtract(enemy.pos, self.pos);
        float dist = Vector2Length(d);
        if (dist - enemy.radius > self.radius + reach) return false;
        if (dist <= enemy.radius) return true;
        float diff = atan2f(d.y, d.x) - aim;
        while (diff > PI) diff -= 2.0f * PI;
        while (diff < -PI) diff += 2.0f * PI;
        float body = asinf(std::min(1.0f, enemy.radius / dist));
        return std::fabs(diff) - body <= CONE_DEG * DEG2RAD / 2.0f;
    }

    void sweep(Champion& self, Champion& enemy) {
        if (enemy.health <= 0 || !in_cone(self, enemy, OUTER)) return;
        float bonus_ad = (float)(self.attack_damage - self.base_attack_damage);
        deal_damage(self, enemy, rank_value(DAMAGE, rank) + BONUS_AD_RATIO * bonus_ad, DamageType::Physical);
        if (enemy.health <= 0) return;
        float share = rank_value(HEALTH_SHARE, rank) + HEALTH_PER_100_BONUS_AD * bonus_ad / 100.0f;
        int dealt = deal_damage(self, enemy, share * enemy.max_health, DamageType::Physical);
        self.heal((float)dealt);
        slow_timer = enemy.cc_duration(SLOW_DURATION);
    }

public:
    explicit CamilleW(int r = 1) {
        rank = r;
        name = "Tactical Sweep";
        cooldown = rank_value(COOLDOWN, rank);
        static constexpr float COST[5] = {50, 55, 60, 65, 70};
        mana_cost = rank_value(COST, rank);
    }

    bool active() const override { return charging; }

    bool wants_to_cast(const AbilityContext& ctx) const override {
        if (charging || cooldown_timer > 0.0f || ctx.enemy.health <= 0) return false;
        float dist = Vector2Distance(ctx.self.pos, ctx.enemy.pos);
        return dist - ctx.enemy.radius <= ctx.self.radius + OUTER;
    }

    void cast(const AbilityContext& ctx) override {
        Vector2 to_enemy = Vector2Subtract(ctx.enemy.pos, ctx.self.pos);
        aim = atan2f(to_enemy.y, to_enemy.x);
        charging = true;
        timer = 0.0f;
        ctx.self.can_attack = false;
    }

    void on_update(const AbilityContext& ctx, float dt) override {
        Champion& self = ctx.self;
        Champion& enemy = ctx.enemy;
        if (linger > 0.0f) linger = std::max(0.0f, linger - dt);
        if (slow_timer > 0.0f) {   // 80% at first, fading to nothing
            slow_timer = std::max(0.0f, slow_timer - dt);
            float full = enemy.cc_duration(SLOW_DURATION);
            if (slow_timer > 0.0f && full > 0.0f) enemy.apply_slow(SLOW_AMOUNT * slow_timer / full, 0.05f, SLOW_SOURCE);
        }
        if (!charging) return;
        timer += dt;
        if (timer < CHARGE_TIME) return;
        charging = false;
        self.can_attack = true;
        linger = LINGER;
        sweep(self, enemy);
    }

    void on_draw(const AbilityContext& ctx) const override {
        if (!charging && linger <= 0.0f) return;
        bool flash = linger > 0.0f;
        float deg = aim * RAD2DEG;
        float r = ctx.self.radius;
        float a0 = deg - CONE_DEG / 2.0f, a1 = deg + CONE_DEG / 2.0f;
        DrawCircleSector(ctx.self.pos, r + OUTER, a0, a1, 32, Color{175, 188, 200, (unsigned char)(flash ? 140 : 85)});
    }
};

// E (Hookshot, then Wall Dive), aimed at the walls of the arena (or of the Death Realm, when she's in
// one). When a wall is within reach of her hook (296 pixels, 800 units) and the enemy is close enough
// to that wall to dive at, she fires the hook at the nearest such point of the wall, then pulls herself
// onto it. She hangs there for up to 1 second and dives at the enemy as soon as they are within 296
// pixels of her (800 units: the range against champions); if they never come, she dives toward them
// anyway after the second, 148 pixels (400 units). The dive stops early if it reaches the enemy. On
// landing, an enemy within 48 pixels of her edge (130 units) takes physical damage and is stunned
// for 0.75 seconds (here: unable to move, attack or cast), and she gets bonus attack speed for 5
// seconds. She can't walk on her own for the whole thing. The hook's speed is 518 pixels per second
// (1400 units); the wiki has no speed for the pull, so it uses the same; the dive is 1050 units plus
// her move speed. A light line shows the hook. She doesn't hook while charging Tactical Sweep or
// during her ult. (Not implemented: the knockback on landing.)
class CamilleE : public Ability {
    static constexpr float HOOK_RANGE = 296.0f;        // past her edge
    static constexpr float HOOK_SPEED = 518.0f;
    static constexpr float PULL_SPEED = 518.0f;        // a guess: the wiki has no number
    static constexpr float HANG_TIME = 1.0f;
    static constexpr float DIVE_RANGE = 148.0f;
    static constexpr float DIVE_RANGE_CHAMPION = 296.0f;
    static constexpr float DIVE_BASE_SPEED = 389.0f;   // 1050 units, plus her move speed
    static constexpr float LANDING_RADIUS = 48.0f;
    static constexpr float STUN = 0.75f;
    static constexpr float BONUS_AD_RATIO = 0.75f;
    static constexpr float ATTACK_SPEED_DURATION = 5.0f;
    static constexpr float COOLDOWN[5] = {16, 15, 14, 13, 12};
    static constexpr float DAMAGE[5] = {60, 90, 120, 150, 180};
    static constexpr float ATTACK_SPEED[5] = {0.40f, 0.45f, 0.50f, 0.55f, 0.60f};

    enum class State { Idle, Hooking, Pulling, Hanging, Diving };
    State state = State::Idle;
    Vector2 wall_point{0, 0};   // where the hook grabs
    Vector2 perch{0, 0};        // where she hangs: her edge against the wall
    Vector2 hook_tip{0, 0};
    Vector2 dive_target{0, 0};
    float timer = 0.0f;
    float attack_speed_timer = 0.0f;
    float attack_speed_given = 0.0f;

    static Rectangle walls_of(const Champion& self, const Champion& enemy) {
        Rectangle walls = self.arena;
        ::arena_override(self, enemy, walls);   // the realm's walls, if there is one
        return walls;
    }

    // The point of the walls she would grab: within hook reach, as close to the enemy as possible, and
    // close enough to the enemy to dive at them from there. false if there is none.
    bool pick_wall(const Champion& self, const Champion& enemy, Vector2& grab, Vector2& hang) const {
        Rectangle w = walls_of(self, enemy);
        float r = self.radius;
        float left = w.x, right = w.x + w.width, top = w.y, bottom = w.y + w.height;
        // the nearest point of each wall to her, and where her center would be hanging there
        Vector2 grabs[4] = {{left, std::clamp(self.pos.y, top + r, bottom - r)},
                            {right, std::clamp(self.pos.y, top + r, bottom - r)},
                            {std::clamp(self.pos.x, left + r, right - r), top},
                            {std::clamp(self.pos.x, left + r, right - r), bottom}};
        Vector2 hangs[4] = {{left + r, grabs[0].y}, {right - r, grabs[1].y}, {grabs[2].x, top + r}, {grabs[3].x, bottom - r}};
        bool found = false;
        float best = 1e9f;
        for (int i = 0; i < 4; i++) {
            if (Vector2Distance(self.pos, grabs[i]) > r + HOOK_RANGE) continue;          // out of hook reach
            if (Vector2Distance(self.pos, hangs[i]) < r) continue;                        // already on it
            float to_enemy = Vector2Distance(hangs[i], enemy.pos) - r - enemy.radius;
            if (to_enemy > DIVE_RANGE_CHAMPION || to_enemy >= best) continue;            // can't dive at them
            best = to_enemy;
            grab = grabs[i];
            hang = hangs[i];
            found = true;
        }
        return found;
    }

    void start_dive(const Champion& self, const Champion& enemy, float reach) {
        Vector2 d = Vector2Subtract(enemy.pos, self.pos);
        float dist = Vector2Length(d);
        Vector2 dir = dist > 0.001f ? Vector2Scale(d, 1.0f / dist) : Vector2{1, 0};
        dive_target = Vector2Add(self.pos, Vector2Scale(dir, reach));
        state = State::Diving;
    }

    void land(Champion& self, Champion& enemy) {
        state = State::Idle;
        self.stand_still--;
        if (enemy.health > 0 && Vector2Distance(self.pos, enemy.pos) - self.radius - enemy.radius <= LANDING_RADIUS) {
            float bonus_ad = (float)(self.attack_damage - self.base_attack_damage);
            deal_damage(self, enemy, rank_value(DAMAGE, rank) + BONUS_AD_RATIO * bonus_ad, DamageType::Physical);
            enemy.apply_airborne(enemy.cc_duration(STUN));
        }
        if (attack_speed_timer <= 0.0f) {
            attack_speed_given = rank_value(ATTACK_SPEED, rank);
            self.bonus_attack_speed += attack_speed_given;
        }
        attack_speed_timer = ATTACK_SPEED_DURATION;
    }

    // Move her toward `to` at `speed`; true once she's there.
    static bool move_toward(Champion& self, Vector2 to, float speed, float dt) {
        Vector2 d = Vector2Subtract(to, self.pos);
        float dist = Vector2Length(d);
        float step = speed * dt;
        if (dist <= step) { self.pos = to; return true; }
        self.pos = Vector2Add(self.pos, Vector2Scale(d, step / dist));
        return false;
    }

public:
    explicit CamilleE(int r = 1) {
        rank = r;
        name = "Hookshot";
        cooldown = rank_value(COOLDOWN, rank);
        mana_cost = 70.0f;
    }

    bool active() const override { return state != State::Idle; }

    bool wants_to_cast(const AbilityContext& ctx) const override {
        if (state != State::Idle || cooldown_timer > 0.0f || ctx.enemy.health <= 0) return false;
        if (ctx.self.stand_still > 0) return false;   // already being moved by something (her ult's leap)
        const Ability* ult = ctx.self.abilities[Slot::R].get();
        if (ult && ult->active()) return false;       // no hooking out of her own zone
        const Ability* sweep = ctx.self.abilities[Slot::W].get();
        if (sweep && sweep->active()) return false;   // nor away from her own Tactical Sweep
        Vector2 grab, hang;
        return pick_wall(ctx.self, ctx.enemy, grab, hang);
    }

    void cast(const AbilityContext& ctx) override {
        pick_wall(ctx.self, ctx.enemy, wall_point, perch);
        hook_tip = ctx.self.pos;
        state = State::Hooking;
        timer = 0.0f;
        ctx.self.stand_still++;
    }

    void on_update(const AbilityContext& ctx, float dt) override {
        Champion& self = ctx.self;
        Champion& enemy = ctx.enemy;
        if (attack_speed_timer > 0.0f) {
            attack_speed_timer -= dt;
            if (attack_speed_timer <= 0.0f) { self.bonus_attack_speed -= attack_speed_given; attack_speed_given = 0.0f; }
        }

        switch (state) {
        case State::Idle:
            return;
        case State::Hooking: {   // the hook flies to the wall
            Vector2 d = Vector2Subtract(wall_point, hook_tip);
            float dist = Vector2Length(d), step = HOOK_SPEED * dt;
            if (dist <= step) { hook_tip = wall_point; state = State::Pulling; }
            else hook_tip = Vector2Add(hook_tip, Vector2Scale(d, step / dist));
            return;
        }
        case State::Pulling:     // she pulls herself onto the wall
            if (move_toward(self, perch, PULL_SPEED, dt)) { state = State::Hanging; timer = 0.0f; }
            return;
        case State::Hanging: {
            timer += dt;
            float gap = Vector2Distance(self.pos, enemy.pos) - self.radius - enemy.radius;
            if (enemy.health > 0 && gap <= DIVE_RANGE_CHAMPION) start_dive(self, enemy, DIVE_RANGE_CHAMPION);
            else if (timer >= HANG_TIME) start_dive(self, enemy, DIVE_RANGE);
            return;
        }
        case State::Diving: {
            float touching = self.radius + enemy.radius;
            bool arrived = move_toward(self, dive_target, DIVE_BASE_SPEED + self.current_speed(), dt);
            bool reached_enemy = enemy.health > 0 && Vector2Distance(self.pos, enemy.pos) <= touching;
            if (arrived || reached_enemy) land(self, enemy);
            return;
        }
        }
    }

    void on_draw(const AbilityContext& ctx) const override {
        if (state == State::Hooking || state == State::Pulling || state == State::Hanging) {
            Vector2 tip = state == State::Hooking ? hook_tip : wall_point;
            DrawLineEx(ctx.self.pos, tip, 3.0f, Color{200, 205, 215, 200});
            DrawCircleV(tip, 5.0f, Color{220, 225, 235, 230});
        }
    }
};

// R (The Hextech Ultimatum): cast when the enemy is within 176 pixels, center to center (475 units).
// She leaps at them over 0.5 seconds, following them, and lands touching them. That makes a hexagonal
// zone around where she lands, reaching 170 pixels from its center to its corners (a bit more than
// the game's 425 units), for 2.5 / 3.25 / 4 seconds: neither of them can leave it (they bounce off its
// edge), and her basic attacks on the enemy deal 4 / 6 / 8% of their current health as bonus magic
// damage. Cancelled if the enemy dies during the leap. Drawn as a hexagon with a dark blue outline and
// a faint blue fill. She won't cast Hookshot while the zone lasts. (Not implemented: being
// untargetable during the leap, the knockaway of other enemies, and ending early if she leaves the
// zone, since she can't.)
class CamilleR : public Ability {
    static constexpr float LEAP_TIME = 0.5f;
    static constexpr float RANGE = 176.0f;
    static constexpr float ZONE_RADIUS = 170.0f;
    static constexpr float COOLDOWN[3] = {140, 115, 90};
    static constexpr float DURATION[3] = {2.5f, 3.25f, 4.0f};
    static constexpr float CURRENT_HEALTH[3] = {0.04f, 0.06f, 0.08f};

    enum class State { Idle, Leaping, Zone };
    State state = State::Idle;
    float timer = 0.0f;
    Vector2 center{0, 0};

    // Keep a champion inside the hexagon: push it back in off any side it crossed and bounce it off.
    // The hexagon has corners at 0, 60, 120... degrees (as DrawPoly draws it), so its sides face 30,
    // 90, 150... degrees, at the apothem from the center.
    void keep_inside(Champion& c) const {
        float apothem = ZONE_RADIUS * cosf(PI / 6.0f);
        for (int k = 0; k < 6; k++) {
            float a = (30.0f + 60.0f * k) * DEG2RAD;
            Vector2 n{cosf(a), sinf(a)};
            float over = Vector2DotProduct(Vector2Subtract(c.pos, center), n) - (apothem - c.radius);
            if (over <= 0.0f) continue;
            c.pos = Vector2Subtract(c.pos, Vector2Scale(n, over));
            float out = Vector2DotProduct(c.vel, n);
            if (out > 0.0f) c.vel = Vector2Subtract(c.vel, Vector2Scale(n, 2.0f * out));
        }
    }

public:
    explicit CamilleR(int r = 1) {
        rank = r;
        name = "The Hextech Ultimatum";
        cooldown = rank_value(COOLDOWN, rank);
        mana_cost = 100.0f;
    }

    bool active() const override { return state != State::Idle; }

    bool wants_to_cast(const AbilityContext& ctx) const override {
        return state == State::Idle && cooldown_timer <= 0.0f && ctx.enemy.health > 0 && ctx.self.stand_still <= 0 &&
               Vector2Distance(ctx.self.pos, ctx.enemy.pos) <= RANGE;
    }

    void cast(const AbilityContext& ctx) override {
        state = State::Leaping;
        timer = 0.0f;
        ctx.self.stand_still++;
    }

    void on_basic_hit(const AbilityContext& ctx, int /*dmg*/) override {
        if (state != State::Zone || ctx.enemy.health <= 0) return;
        deal_damage(ctx.self, ctx.enemy, rank_value(CURRENT_HEALTH, rank) * ctx.enemy.health, DamageType::Magic);
    }

    void on_update(const AbilityContext& ctx, float dt) override {
        Champion& self = ctx.self;
        Champion& enemy = ctx.enemy;
        if (state == State::Idle) return;
        timer += dt;

        if (state == State::Leaping) {
            if (enemy.health <= 0) { state = State::Idle; self.stand_still--; return; }   // cancelled
            // close in so she lands touching them exactly when the leap ends
            Vector2 d = Vector2Subtract(enemy.pos, self.pos);
            float dist = Vector2Length(d);
            float gap = dist - (self.radius + enemy.radius);
            float left = std::max(LEAP_TIME - timer, dt);
            if (gap > 0.0f && dist > 0.001f) self.pos = Vector2Add(self.pos, Vector2Scale(d, std::min(gap, gap * dt / left) / dist));
            if (timer < LEAP_TIME) return;
            self.stand_still--;
            center = self.pos;
            state = State::Zone;
            timer = 0.0f;
            return;
        }

        if (timer >= rank_value(DURATION, rank) || enemy.health <= 0) { state = State::Idle; return; }
        keep_inside(self);
        keep_inside(enemy);
    }

    void on_draw(const AbilityContext& ctx) const override {
        if (state == State::Leaping) {
            DrawLineEx(ctx.self.pos, ctx.enemy.pos, 3.0f, Color{40, 70, 170, 180});
        } else if (state == State::Zone) {
            DrawPoly(center, 6, ZONE_RADIUS, 0.0f, Color{80, 130, 230, 35});
            DrawPolyLinesEx(center, 6, ZONE_RADIUS, 0.0f, 3.0f, Color{25, 50, 140, 255});
        }
    }
};
