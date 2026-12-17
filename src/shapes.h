#pragma once
#include "raylib.h"
#include "raymath.h"
#include <algorithm>
#include <cmath>

// raylib skips triangles that are wound the wrong way round, so put the corners in the order it wants.
inline void draw_triangle_facing(Vector2 a, Vector2 b, Vector2 c, Color color) {
    float cross = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
    if (cross > 0.0f) std::swap(b, c);
    DrawTriangle(a, b, c, color);
}

// A strip along a direction whose width changes from one end to the other: a straight line when both
// widths match (Mordekaiser's Death's Grasp), a line that widens a little (his Obliterate).
struct Trapezoid {
    Vector2 origin{0, 0};
    Vector2 dir{1, 0};           // unit vector
    float start = 0.0f;          // distance from the origin where the strip begins
    float length = 0.0f;
    float near_half_width = 0.0f;
    float far_half_width = 0.0f;

    // Does any part of a circle (a champion) touch it?
    bool touches(Vector2 center, float radius) const {
        Vector2 d = Vector2Subtract(center, origin);
        float along = Vector2DotProduct(d, dir);
        float across = std::fabs(d.x * dir.y - d.y * dir.x);
        if (along < start - radius || along > start + length + radius) return false;
        float t = std::clamp((along - start) / length, 0.0f, 1.0f);
        float half = near_half_width + (far_half_width - near_half_width) * t;
        return across <= half + radius;
    }

    void draw(Color color) const {
        Vector2 perp{-dir.y, dir.x};
        Vector2 near_c = Vector2Add(origin, Vector2Scale(dir, start));
        Vector2 far_c = Vector2Add(origin, Vector2Scale(dir, start + length));
        Vector2 a = Vector2Add(near_c, Vector2Scale(perp, near_half_width));
        Vector2 b = Vector2Subtract(near_c, Vector2Scale(perp, near_half_width));
        Vector2 c = Vector2Subtract(far_c, Vector2Scale(perp, far_half_width));
        Vector2 d = Vector2Add(far_c, Vector2Scale(perp, far_half_width));
        draw_triangle_facing(a, b, c, color);
        draw_triangle_facing(a, c, d, color);
    }
};
