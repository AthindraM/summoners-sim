#pragma once
#include "ability.h"
#include "champion.h"
#include "combat.h"
#include <algorithm>
#include <cmath>

// Values below come from the League wiki unless noted; arrays are indexed by
// rank (rank 1 first).

// Passive (Hemorrhage): every basic hit puts a stack of Hemorrhage on the
// target for 5 seconds (refreshed by each new stack, max 5). Each stack deals
// 12 + level (+30% bonus AD) physical damage in total over those 5 seconds,
// reduced by armor. At 5 stacks Darius gains bonus AD (Noxian Might, 35 at
// level 1 up to 235 at level 18) for as long as the stacks last. One small red
// sphere orbits the target per stack.
class DariusPassive : public Ability {
  static constexpr int MAX_STACKS = 5;
  static constexpr float STACK_DURATION =
      5.0f; // seconds; every new stack refreshes it
  static constexpr float BLEED_BONUS_AD_RATIO = 0.30f;
  // Bonus AD gained at 5 stacks, by level (index 0 = level 1): 30 + 5 per level
  // up to level 10, then +10 per level up to level 13, then +25 per level. Edit
  // any entry here.
  static constexpr int MIGHT_BONUS_AD[MAX_LEVEL] = {
      35, 40, 45,  50,  55,  60,  65,  70,  75,
      80, 90, 100, 110, 135, 160, 185, 210, 235};
  static constexpr float ORBIT_SPEED = 3.0f; // radians per second
  static constexpr float ORBIT_GAP = 14.0f;  // distance from the target's edge
  static constexpr float SPHERE_RADIUS = 7.0f;

  // Damage of one stack (before the bonus AD part), total over STACK_DURATION.
  static float bleed_base(int level) { return 12.0f + level; }
  static int might_bonus_ad(int level) {
    return MIGHT_BONUS_AD[std::clamp(level, 1, MAX_LEVEL) - 1];
  }

  int stacks = 0;
  float stack_timer = 0.0f; // seconds until the stacks fall off
  float bleed_owed =
      0.0f; // post-armor bleed damage not yet dealt (it is dealt in whole HP)
  bool might_active =
      false;           // is the bonus AD currently added to attack_damage?
  int might_bonus = 0; // how much bonus AD is currently added
  float orbit_angle = 0.0f;

  void clear(Champion &self) {
    stacks = 0;
    stack_timer = 0.0f;
    bleed_owed = 0.0f;
    if (might_active) {
      self.attack_damage -= might_bonus;
      might_bonus = 0;
      might_active = false;
    }
  }

public:
  explicit DariusPassive(int /*rank*/ = 1) { name = "Hemorrhage"; }

  int stack_count() const { return stacks; }
  bool active() const override { return might_active; }

  // Add a stack of Hemorrhage (or refresh at max); also used by abilities like
  // Q.
  void add_stack(Champion &self) {
    stacks = std::min(stacks + 1, MAX_STACKS);
    stack_timer = STACK_DURATION;
    if (stacks == MAX_STACKS && !might_active) {
      might_bonus = might_bonus_ad(self.level);
      self.attack_damage += might_bonus; // shows up in the AD stat
      might_active = true;
    }
  }

  void on_basic_hit(const AbilityContext &ctx, int dmg) override {
    if (dmg <= 0)
      return;
    add_stack(ctx.self);
  }

  void on_update(const AbilityContext &ctx, float dt) override {
    orbit_angle += ORBIT_SPEED * dt;
    if (stacks == 0)
      return;

    // Each stack deals per_stack in total over STACK_DURATION, so this step's
    // share is stacks * per_stack * dt / STACK_DURATION. It is reduced by armor
    // here and dealt in whole HP as it builds up, so rounding never eats small
    // amounts of damage.
    float bonus_ad =
        (float)(ctx.self.attack_damage - ctx.self.base_attack_damage);
    float per_stack =
        bleed_base(ctx.self.level) + BLEED_BONUS_AD_RATIO * bonus_ad;
    float mult = damage_multiplier(ctx.enemy, DamageType::Physical,
                                   ctx.self.armor_pen); // armor, pen, reduction
    bleed_owed += stacks * per_stack * dt / STACK_DURATION * mult;
    int whole = (int)bleed_owed;
    if (whole > 0 && mult > 0.0f) {
      bleed_owed -= whole;
      deal_damage(ctx.self, ctx.enemy, whole / mult, DamageType::Physical);
    }

    stack_timer -= dt;
    if (stack_timer <= 0.0f) {
      int rest = (int)std::lround(bleed_owed); // pay out what's left, rounded
      if (rest > 0 && mult > 0.0f)
        deal_damage(ctx.self, ctx.enemy, rest / mult, DamageType::Physical);
      clear(ctx.self);
    }
  }

  void on_draw(const AbilityContext &ctx) const override {
    const Champion &target = ctx.enemy;
    float orbit_radius = target.radius + ORBIT_GAP;
    for (int i = 0; i < stacks; i++) {
      float angle = orbit_angle + i * (2.0f * PI / MAX_STACKS);
      DrawCircleV({target.pos.x + cosf(angle) * orbit_radius,
                   target.pos.y + sinf(angle) * orbit_radius},
                  SPHERE_RADIUS, RED);
    }
  }
};

// Q (Decimate): cast automatically whenever it's off cooldown, whether or not
// the enemy is in reach (so it can miss). For the 1 second cast Darius can't
// basic attack (collisions still happen, so the enemy can still hit him), and
// he hefts his axe for 0.75 seconds, then swings it around himself.
//   - Hit by the outer ring (the blade): physical damage, applies a Hemorrhage
//   stack, and heals
//     Darius for 17% of his missing health (17% per champion hit, max 51%).
//   - Hit only by the inner circle (the handle): 35% of that damage, no stack,
//   no heal.
// The radii are in pixels, scaled down from the game's 460 / 240 units to fit
// the arena. Costs 25 / 30 / 35 / 40 / 45 mana.
class DariusQ : public Ability {
  static constexpr float INNER_RADIUS = 120.0f; // pixels
  static constexpr float WINDUP = 0.75f;        // seconds until the swing
  static constexpr float CAST_DURATION = 1.0f;  // seconds he can't basic attack
  static constexpr float OUTER_RADIUS = 175.0f; // pixels
  static constexpr float INNER_DAMAGE_MULT = 0.35f;
  static constexpr float HEAL_PER_TARGET = 0.17f; // of missing health
  static constexpr float HEAL_MAX = 0.51f;
  static constexpr int SEGMENTS = 90; // smoothness of the indicator circles
  static constexpr float COOLDOWN[5] = {9, 7.75f, 6.5f, 5.25f, 4};
  static constexpr float COST[5] = {25, 30, 35, 40, 45};
  static constexpr float BASE_DAMAGE[5] = {50, 80, 110, 140, 170};
  static constexpr float AD_RATIO[5] = {1.00f, 1.10f, 1.20f, 1.30f,
                                        1.40f}; // of his total attack damage

  bool casting = false;
  bool swung = false;
  float cast_time = 0.0f;

  void swing(const AbilityContext &ctx) {
    Champion &self = ctx.self;
    Champion &enemy = ctx.enemy;
    float d = Vector2Distance(self.pos, enemy.pos);
    // any part of the enemy touching the ring = hit by the blade;
    // entirely inside the inner circle = hit by the handle only
    bool blade =
        (d + enemy.radius > INNER_RADIUS) && (d - enemy.radius <= OUTER_RADIUS);
    bool handle = !blade && (d + enemy.radius <= INNER_RADIUS);
    if (!blade && !handle)
      return;

    float raw = rank_value(BASE_DAMAGE, rank) +
                rank_value(AD_RATIO, rank) * self.attack_damage;
    if (handle)
      raw *= INNER_DAMAGE_MULT;
    deal_damage(self, enemy, raw, DamageType::Physical);

    if (blade) {
      if (auto *passive =
              dynamic_cast<DariusPassive *>(self.abilities[Slot::P].get()))
        passive->add_stack(self);
      float missing = (float)(self.max_health - self.health);
      int champions_hit = 1; // only one enemy exists for now
      self.heal(missing * std::min(HEAL_PER_TARGET * champions_hit, HEAL_MAX));
    }
  }

public:
  explicit DariusQ(int r = 1) {
    rank = r;
    name = "Decimate";
    cooldown = rank_value(COOLDOWN, rank);
    mana_cost = rank_value(COST, rank);
    range = 1e9f; // no target needed: it fires whenever it's off cooldown
  }

  bool active() const override { return casting; }

  void cast(const AbilityContext &ctx) override {
    casting = true;
    swung = false;
    cast_time = 0.0f;
    ctx.self.can_attack = false;
  }

  void on_update(const AbilityContext &ctx, float dt) override {
    if (!casting)
      return;
    cast_time += dt;
    if (!swung && cast_time >= WINDUP) {
      swung = true;
      swing(ctx);
    }
    if (cast_time >= CAST_DURATION) {
      casting = false;
      ctx.self.can_attack = true;
    }
  }

  // Faded red ring for the blade (outer edge), lighter red disc for the handle
  // (inner circle). They sit side by side, so the colors never overlap. Both
  // flash brighter right after the swing.
  void on_draw(const AbilityContext &ctx) const override {
    if (!casting)
      return;
    float boost = swung ? 1.8f : 1.0f;
    Vector2 c = ctx.self.pos;
    DrawRing(c, INNER_RADIUS, OUTER_RADIUS, 0.0f, 360.0f, SEGMENTS,
             Color{160, 25, 25, (unsigned char)(110 * boost)});
    DrawRing(c, 45, INNER_RADIUS, 0.0f, 360.0f, SEGMENTS,
             Color{200, 30, 30, (unsigned char)(60 * boost)});
  }
};

// W (Crippling Strike, modified): cast automatically whenever it's off cooldown
// (5 seconds, counted from the cast). His next basic attack within 4 seconds is
// empowered: it applies 2 Hemorrhage stacks (the 1 every basic attack applies,
// plus 1 more), slows the enemy by 90% for 1 second (shorter with tenacity),
// and deals bonus physical damage equal to a share of his AD. The cast resets
// his basic attack timer. A bright red ring is drawn around him while the
// empowerment is ready. (Not implemented: the 25 bonus range, the uncancellable
// windup, crits, and the cooldown refund on a kill.) Costs 40 mana.
class DariusW : public Ability {
  static constexpr float EMPOWER_WINDOW =
      4.0f; // seconds to land the empowered attack
  static constexpr float SLOW_DURATION = 1.0f; // seconds
  static constexpr float SLOW_AMOUNT = 0.90f;  // fraction of move speed removed
  static constexpr int EXTRA_STACKS =
      1; // on top of the 1 stack a basic attack already applies
  static constexpr float BONUS_AD_RATIO[5] = {
      0.40f, 0.45f, 0.50f, 0.55f, 0.60f}; // of his total attack damage

  float empower_timer = 0.0f;

public:
  explicit DariusW(int r = 1) {
    rank = r;
    name = "Crippling Strike";
    cooldown = 5.0f;
    mana_cost = 40.0f;
    range = 1e9f; // no target needed: it fires whenever it's off cooldown
  }

  bool active() const override { return empower_timer > 0.0f; }

  void cast(const AbilityContext &ctx) override {
    empower_timer = EMPOWER_WINDOW;
    ctx.self.attack_timer = 0.0f; // resets his basic attack timer
  }

  void on_update(const AbilityContext & /*ctx*/, float dt) override {
    empower_timer = std::max(0.0f, empower_timer - dt);
  }

  // Runs after the passive's own hook, so the basic attack's normal stack is
  // already on.
  void on_basic_hit(const AbilityContext &ctx, int /*dmg*/) override {
    if (empower_timer <= 0.0f)
      return;
    empower_timer = 0.0f; // used up by this attack

    deal_damage(ctx.self, ctx.enemy,
                rank_value(BONUS_AD_RATIO, rank) * ctx.self.attack_damage,
                DamageType::Physical);
    if (auto *passive =
            dynamic_cast<DariusPassive *>(ctx.self.abilities[Slot::P].get())) {
      for (int i = 0; i < EXTRA_STACKS; i++)
        passive->add_stack(ctx.self);
    }
    ctx.enemy.apply_slow(SLOW_AMOUNT, ctx.enemy.cc_duration(SLOW_DURATION));
  }

  void on_draw(const AbilityContext &ctx) const override {
    if (empower_timer <= 0.0f)
      return;
    float r = ctx.self.radius;
    DrawRing(ctx.self.pos, r + 3.0f, r + 8.0f, 0.0f, 360.0f, 64,
             Color{255, 40, 40, 255});
  }
};

// E (Apprehend): the passive is armor penetration (applied as soon as the
// ability is learned). The active casts automatically whenever it's off
// cooldown, aimed at where the enemy is at that moment; the aim is locked for
// the cast, so an enemy that moves out of the cone in the meantime is missed. A
// light gray cone shows the cast. After the 0.25 second cast, an enemy inside
// the cone (50 degrees wide) is pulled to Darius, then rebounds off him,
// staying airborne (it can't move, attack or cast) for the pull and the
// rebound, and is slowed by 40% for 1 second starting at the rebound. Since the
// pull ends with the enemy touching Darius, his collision basic attack follows.
// The range and rebound distance are in pixels, scaled down from the game's 535
// and 150 units. (Not implemented: the short lockout on his own casts and
// movement after the cast.) Costs 70 / 60 / 50 / 40 / 30 mana.
class DariusE : public Ability {
  static constexpr float CAST_TIME = 0.25f;
  static constexpr float RANGE =
      200.0f; // pixels the cone reaches past his edge
  static constexpr float CONE_ANGLE_DEG = 50.0f; // full width of the cone
  static constexpr float CONE_LINGER =
      0.2f; // seconds the cone stays on screen after the sweep
  static constexpr float PULL_SPEED = 1600.0f;     // pixels per second
  static constexpr float REBOUND_DISTANCE = 56.0f; // pixels
  static constexpr float REBOUND_TIME = 0.5f;      // seconds
  static constexpr float SLOW_AMOUNT = 0.40f;
  static constexpr float SLOW_DURATION = 1.0f;
  static constexpr float COOLDOWN[5] = {26, 23.5f, 21, 18.5f, 16};
  static constexpr float COST[5] = {70, 60, 50, 40, 30};
  static constexpr float ARMOR_PEN[5] = {0.20f, 0.25f, 0.30f, 0.35f, 0.40f};

  enum class State { Idle, Casting, Pulling, Rebounding };
  State state = State::Idle;
  float timer = 0.0f;
  Vector2 rebound_dir{0, 0};
  float rebound_left = 0.0f;
  bool pen_applied = false;
  float aim_angle = 0.0f; // radians; where the enemy was when the cast started
  float cone_linger = 0.0f; // seconds left showing the cone after the sweep

  // Is any part of the enemy inside the cone (from Darius's center, RANGE past
  // his edge)?
  bool in_cone(const Champion &self, const Champion &enemy) const {
    Vector2 d = Vector2Subtract(enemy.pos, self.pos);
    float dist = Vector2Length(d);
    if (dist - enemy.radius > self.radius + RANGE)
      return false; // too far
    if (dist <= enemy.radius)
      return true; // right on top of him
    float diff = atan2f(d.y, d.x) - aim_angle;
    while (diff > PI)
      diff -= 2.0f * PI;
    while (diff < -PI)
      diff += 2.0f * PI;
    float body = asinf(std::min(
        1.0f, enemy.radius / dist)); // the enemy's width as seen from Darius
    return std::fabs(diff) - body <= CONE_ANGLE_DEG * DEG2RAD / 2.0f;
  }

public:
  explicit DariusE(int r = 1) {
    rank = r;
    name = "Apprehend";
    cooldown = rank_value(COOLDOWN, rank);
    mana_cost = rank_value(COST, rank);
    range = 1e9f; // no target needed: it fires whenever it's off cooldown
  }

  bool active() const override { return state != State::Idle; }

  void cast(const AbilityContext &ctx) override {
    Vector2 to_enemy = Vector2Subtract(ctx.enemy.pos, ctx.self.pos);
    aim_angle =
        atan2f(to_enemy.y,
               to_enemy.x); // locked in now; the cone does not follow the enemy
    state = State::Casting;
    timer = 0.0f;
  }

  void on_update(const AbilityContext &ctx, float dt) override {
    Champion &self = ctx.self;
    Champion &enemy = ctx.enemy;
    if (!pen_applied) { // the passive part
      self.armor_pen += rank_value(ARMOR_PEN, rank);
      pen_applied = true;
    }
    float touching = self.radius + enemy.radius;
    if (cone_linger > 0.0f)
      cone_linger = std::max(0.0f, cone_linger - dt);

    switch (state) {
    case State::Idle:
      return;

    case State::Casting: {
      timer += dt;
      if (timer < CAST_TIME)
        return;
      float dist = Vector2Distance(self.pos, enemy.pos);
      cone_linger = CONE_LINGER;
      if (enemy.health > 0 &&
          in_cone(self, enemy)) { // the sweep catches the enemy if it is still
                                  // in the cone
        float pull_time = std::max(0.0f, dist - touching) / PULL_SPEED;
        enemy.apply_airborne(pull_time + REBOUND_TIME);
        state = State::Pulling;
      } else {
        state = State::Idle; // missed
      }
      return;
    }

    case State::Pulling: {
      Vector2 to_self = Vector2Subtract(self.pos, enemy.pos);
      float dist = Vector2Length(to_self);
      float step = PULL_SPEED * dt;
      if (dist - step <= touching) { // arrives this step: rebound off Darius
        Vector2 toward =
            dist > 0.001f ? Vector2Scale(to_self, 1.0f / dist) : Vector2{1, 0};
        enemy.pos = Vector2Subtract(self.pos, Vector2Scale(toward, touching));
        rebound_dir = Vector2Scale(toward, -1.0f);
        rebound_left = REBOUND_DISTANCE;
        enemy.apply_slow(SLOW_AMOUNT, enemy.cc_duration(SLOW_DURATION));
        state = State::Rebounding;
      } else {
        enemy.pos = Vector2Add(enemy.pos, Vector2Scale(to_self, step / dist));
      }
      return;
    }

    case State::Rebounding: {
      float step = std::min(rebound_left, REBOUND_DISTANCE / REBOUND_TIME * dt);
      enemy.pos = Vector2Add(enemy.pos, Vector2Scale(rebound_dir, step));
      rebound_left -= step;
      if (rebound_left <= 0.0f)
        state = State::Idle;
      return;
    }
    }
  }

  // A light gray cone from Darius toward where the enemy was when he cast; a
  // little brighter for a moment after the sweep.
  void on_draw(const AbilityContext &ctx) const override {
    bool swept = cone_linger > 0.0f;
    if (state != State::Casting && !swept)
      return;
    float angle = aim_angle * RAD2DEG;
    DrawCircleSector(ctx.self.pos, ctx.self.radius + RANGE,
                     angle - CONE_ANGLE_DEG / 2.0f,
                     angle + CONE_ANGLE_DEG / 2.0f, 32,
                     Color{200, 200, 200, (unsigned char)(swept ? 130 : 80)});
  }
};

// R (Noxian Guillotine): a short cast, then Darius leaps to the enemy and deals
// true damage that grows with the Hemorrhage stacks on them (and with his bonus
// AD), then applies a stack. By default he only casts it when it would kill, as
// long as the enemy is in range; set ONLY_WHEN_LETHAL to false to cast it the
// moment it is ready and in range. If the enemy leaves range during the cast it
// is cancelled without using the cooldown; if it kills, the cooldown resets.
// The range is in pixels, center to center, scaled down from the game's 475
// units. (Not implemented: the reveal, and Noxian Might from a kill, since a
// kill ends the fight.) Costs 100 / 100 / 0 mana (refunded if cancelled; the
// wiki's R cost wasn't read directly, so this one is from memory).
class DariusR : public Ability {
  static constexpr bool ONLY_WHEN_LETHAL = true;
  static constexpr float CAST_TIME = 0.3667f;
  static constexpr float RANGE = 180.0f;
  static constexpr float BASE_RATIO = 0.75f; // of bonus AD
  static constexpr float STACK_RATIO =
      0.15f; // of bonus AD, per Hemorrhage stack
  static constexpr float COOLDOWN[3] = {120, 100, 80};
  static constexpr float COST[3] = {100, 100, 0};
  static constexpr float BASE_DAMAGE[3] = {125, 250, 375}; // true damage
  static constexpr float PER_STACK_DAMAGE[3] = {
      25, 50, 75}; // extra, per Hemorrhage stack

  bool casting = false;
  float cast_timer = 0.0f;

  static const DariusPassive *passive_of(const Champion &self) {
    return dynamic_cast<const DariusPassive *>(self.abilities[Slot::P].get());
  }

  bool in_range(const Champion &self, const Champion &enemy) const {
    return Vector2Distance(self.pos, enemy.pos) <= RANGE;
  }

  float raw_damage(const Champion &self) const {
    const DariusPassive *p = passive_of(self);
    int stacks = p ? p->stack_count() : 0;
    float bonus_ad = (float)(self.attack_damage - self.base_attack_damage);
    return rank_value(BASE_DAMAGE, rank) +
           stacks * rank_value(PER_STACK_DAMAGE, rank) +
           (BASE_RATIO + STACK_RATIO * stacks) * bonus_ad;
  }

public:
  explicit DariusR(int r = 1) {
    rank = r;
    name = "Noxian Guillotine";
    cooldown = rank_value(COOLDOWN, rank);
    mana_cost = rank_value(COST, rank);
  }

  bool active() const override { return casting; }

  bool wants_to_cast(const AbilityContext &ctx) const override {
    const Champion &enemy = ctx.enemy;
    if (casting || cooldown_timer > 0.0f || enemy.health <= 0 ||
        !in_range(ctx.self, enemy))
      return false;
    if (!ONLY_WHEN_LETHAL)
      return true;
    float dealt =
        raw_damage(ctx.self) * damage_multiplier(enemy, DamageType::True);
    return dealt >= enemy.health + enemy.shield; // shields soak true damage too
  }

  void cast(const AbilityContext & /*ctx*/) override {
    casting = true;
    cast_timer = 0.0f;
  }

  void on_update(const AbilityContext &ctx, float dt) override {
    if (!casting)
      return;
    Champion &self = ctx.self;
    Champion &enemy = ctx.enemy;
    cast_timer += dt;
    if (enemy.health <= 0 ||
        !in_range(self, enemy)) { // target got away: cancelled, no cooldown, mana back
      casting = false;
      cooldown_timer = 0.0f;
      self.mana = std::min((float)self.max_mana, self.mana + mana_cost);
      return;
    }
    if (cast_timer < CAST_TIME)
      return;

    casting = false;
    // leap in so he ends up touching the enemy
    Vector2 gap = Vector2Subtract(enemy.pos, self.pos);
    float dist = Vector2Length(gap);
    float touching = self.radius + enemy.radius;
    if (dist > touching)
      self.pos = Vector2Subtract(enemy.pos, Vector2Scale(gap, touching / dist));

    deal_damage(self, enemy, raw_damage(self), DamageType::True);
    if (auto *p = dynamic_cast<DariusPassive *>(self.abilities[Slot::P].get()))
      p->add_stack(self); // applied after the damage
    if (enemy.health <= 0)
      cooldown_timer = 0.0f; // a kill resets it
  }
};
