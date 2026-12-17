#include "ability.h"
#include "champion.h"
#include <algorithm>

bool Ability::wants_to_cast(const AbilityContext& ctx) const {
    if (cooldown_timer > 0.0f) return false;
    float gap = Vector2Distance(ctx.self.pos, ctx.enemy.pos) - ctx.self.radius - ctx.enemy.radius;
    return gap <= range;
}

void tick_abilities(Champion& self, Champion& enemy, float dt) {
    if (self.health <= 0) return;   // the dead don't cast
    self.tick_status(dt);
    AbilityContext ctx{self, enemy};
    for (auto& ab : self.abilities) {
        if (!ab) continue;          // empty slot
        ab->cooldown_timer = std::max(0.0f, ab->cooldown_timer - dt);
        ab->on_update(ctx, dt);
        if (ab->slot != Slot::P && self.can_cast() && ab->wants_to_cast(ctx)) {
            ab->cast(ctx);
            ab->cooldown_timer = ab->cooldown;
        }
    }
}

void draw_abilities(Champion& self, Champion& enemy) {
    if (self.health <= 0 || enemy.health <= 0) return;
    AbilityContext ctx{self, enemy};
    for (auto& ab : self.abilities) {
        if (ab) ab->on_draw(ctx);
    }
}

Color arena_border_color(const Champion& a, const Champion& b) {
    for (const Champion* c : {&a, &b}) {
        for (const auto& ab : c->abilities) {
            if (ab && ab->tints_arena()) return Color{0, 190, 170, 255};   // teal
        }
    }
    return RAYWHITE;
}
