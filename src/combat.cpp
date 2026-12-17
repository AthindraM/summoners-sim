#include "combat.h"
#include <algorithm>
#include <cmath>

float damage_multiplier(const Champion& target, DamageType type, float pen) {
    float kept = 1.0f - std::clamp(pen, 0.0f, 1.0f);   // share of the resistance that still counts
    float resist_mult = 1.0f;
    if (type == DamageType::Physical)   resist_mult = 100.0f / (100.0f + target.armor * kept);
    else if (type == DamageType::Magic) resist_mult = 100.0f / (100.0f + target.magic_resist * kept);
    return resist_mult * (1.0f - target.damage_reduction);
}

int deal_damage(Champion& source, Champion& target, float raw, DamageType type) {
    if (target.health <= 0) return 0;

    int incoming = std::max(0, (int)std::lround(raw * damage_multiplier(target, type, type == DamageType::Magic ? source.magic_pen : source.armor_pen)));
    int absorbed = std::min(incoming, target.shield);
    target.shield -= absorbed;
    int to_health = std::min(incoming - absorbed, target.health);
    target.health -= to_health;
    int dmg = absorbed + to_health;

    AbilityContext ctx{target, source};   // from the target's point of view
    for (auto& ab : target.abilities) {
        if (ab) { ab->on_damage_taken(ctx, dmg); ab->on_damage_received(ctx, dmg, raw); }
    }
    AbilityContext dealer{source, target};
    for (auto& ab : source.abilities) {
        if (ab) ab->on_damage_dealt(dealer, dmg);
    }
    return dmg;
}

void apply_hit(Champion& attacker, Champion& defender) {
    int dmg = deal_damage(attacker, defender, (float)attacker.attack_damage, DamageType::Physical);
    attacker.heal(dmg * attacker.life_steal);

    AbilityContext ctx{attacker, defender};
    for (auto& ab : attacker.abilities) {
        if (ab) ab->on_basic_hit(ctx, dmg);
    }
}

void tick_combat(Champion& a, Champion& b, bool colliding, float dt) {
    a.attack_timer = std::max(0.0f, a.attack_timer - dt);
    b.attack_timer = std::max(0.0f, b.attack_timer - dt);
    if (!colliding) return;

    // both hits are decided before either result matters, so a trade can kill both
    bool a_hits = a.can_attack && !a.is_airborne() && a.attack_timer <= 0.0f;
    bool b_hits = b.can_attack && !b.is_airborne() && b.attack_timer <= 0.0f;
    // cripple slows the attacks: 50% cripple doubles the wait between hits
    if (a_hits) { apply_hit(a, b); a.attack_timer = HIT_COOLDOWN / std::max(0.05f, 1.0f - a.cripple); }
    if (b_hits) { apply_hit(b, a); b.attack_timer = HIT_COOLDOWN / std::max(0.05f, 1.0f - b.cripple); }
}
