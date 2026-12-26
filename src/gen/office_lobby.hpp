#pragma once

#include "gen/office_floor.hpp"

namespace gen {

// Group the two shafts behind one lobby frontage. The lift opens toward
// the street and both stair flights meet the cross aisle behind the core.
inline void pairedCore(InteriorPlan& p, glm::vec2 mid, float side) {
    const auto half = p.stairs->size() * .5f;
    const auto centre = mid - glm::vec2(side * (half.x + .14f), .45f);
    p.stairs = Footprint{centre - half, centre + half};
    const glm::vec2 lift(mid.x + side * 1.23f, p.stairs->max.y + .12f - 1.25f);
    p.shaft = Footprint{lift - glm::vec2(1.23f, 1.25f), lift + glm::vec2(1.23f, 1.25f)};
}

inline void officeLobby(InteriorLayout& out, const InteriorPlan& p, Footprint b, float y) {
    out.rooms.push_back({RoomUse::Lobby, b});
    const auto style = officeStyle(p);
    const auto walnut = style.panel;
    constexpr Surface stone{Material::TrimPaint, {.80f, .77f, .68f}};
    const auto brass = style.metal;
    constexpr Surface dark{Material::TrimPaint, {.055f, .077f, .09f}};
    constexpr Surface leaves{Material::TrimPaint, {.09f, .29f, .12f}};
    const Surface cloth{Material::Cloth, p.seed % 2 ? glm::vec3(.11f, .25f, .28f) : glm::vec3(.42f, .16f, .10f)};
    const auto box = [&](float x, float z, float w, float d, float low, float high, Surface s, bool solid = false) {
        out.parts.push_back({{x - w, y + low, z - d}, {x + w, y + high, z + d}, s, solid});
    };
    // Reserve circulation before placing whole furniture groups. A rejected
    // desk must take its counter, monitors and lighting with it.
    std::vector<Footprint> used;
    if (p.stairs) used.push_back({p.stairs->min - glm::vec2(1.15f, 1.65f), p.stairs->max + glm::vec2(1.15f, 1.65f)});
    if (p.shaft) used.push_back({p.shaft->min - 1.15f, p.shaft->max + glm::vec2(1.15f, 2.45f)});
    if (p.atrium) used.push_back(*p.atrium);
    const float axis = p.shaft ? p.shaft->centre().x : b.centre().x;
    used.push_back({{std::min(p.door.x, axis) - 1.3f, b.min.y}, {std::max(p.door.x, axis) + 1.3f, b.max.y}});
    const auto reserve = [&](float x, float z, float w, float d) {
        const Footprint spot{{x - w, z - d}, {x + w, z + d}};
        if (glm::any(glm::lessThan(spot.min, b.min)) || glm::any(glm::greaterThan(spot.max, b.max))) return false;
        for (const auto& other : used)
            if (glm::all(glm::lessThan(spot.min, other.max)) && glm::all(glm::greaterThan(spot.max, other.min))) return false;
        used.push_back({spot.min - 1.f, spot.max + 1.f});
        return true;
    };
    const float ceiling = p.floors.front().top - y - .16f;
    const auto cladding = [&](float cx, float z, float half) {
        const int n = int(std::ceil(half * 2 / (style.timber ? .17f : .91f)));
        const float pitch = half * 2 / n;
        box(cx, z, half, .04f, 0, ceiling, dark, true);
        for (int i = 0; i < n; ++i) {
            const float dx = (i + .5f) * pitch - half;
            Surface panel = style.panel;
            panel.tint *= .93f + float(rng::hash(p.seed, i) % 13) * .012f;
            box(cx + dx, z + .055f, pitch * .5f - .009f, .022f, .13f, ceiling - .18f, panel);
        }
        box(cx, z + .06f, half, .03f, .075f, .13f, brass);
        box(cx, z + .09f, half, .065f, ceiling - .21f, ceiling - .17f, {Material::TrimPaint, {2.3f, 1.92f, 1.42f}});
    };
    if (p.shaft) {
        const auto& s = *p.shaft;
        const float x = s.centre().x, z = s.max.y;
        if (p.switchback && p.stairs && std::abs(p.stairs->max.y + .12f - z) < .001f) {
            const float cx = p.stairs->centre().x;
            const float half = p.stairs->size().x * .5f + .12f;
            cladding(cx, z + .04f, half);
            box(cx, z + .129f, half, .012f, .14f, .21f, brass);
            box(cx, z + .14f, .78f, .02f, .96f, 2.26f, dark);
            for (int i = 0; i < 4; ++i)
                box(cx - .39f + .26f * i, z + .18f, .13f, .02f, 1.2f, 1.4f + .2f * i, brass);
        }
        box(x, z + 1.2f, 1.45f, 1.f, .002f, .018f, dark);
        box(x, z + .26f, 1.35f, .26f, ceiling - .23f, ceiling, walnut);
        box(x, z + .36f, 1.18f, .045f, ceiling - .26f, ceiling - .23f, brass);
        for (float side : {-1.f, 1.f}) {
            box(x + side * 1.25f, s.centre().y, .02f, 1.25f, 0, ceiling, walnut);
            box(x + side * 1.17f, z + .17f, .035f, .02f, 0, ceiling - .23f, brass);
        }
    }
    const float side = p.stairs && p.stairs->centre().x > b.centre().x ? -1.f : 1.f;
    bool reception = false;
    for (float sign : {side, -side}) {
        for (float z : {p.shaft ? p.shaft->max.y : b.centre().y, b.max.y - 3.f, b.centre().y}) {
            if (reception) break;
            const float edge = sign > 0 ? b.max.x : b.min.x;
            const float x = edge - sign * std::clamp(b.size().x * .24f, 2.f, 7.f);
            if (!reserve(x, z, 1.84f, 1.35f)) continue;
            reception = true;
            cladding(x, z - 1.29f, 1.8f);
            box(x, z, 1.68f, .43f, 0, 1.f, walnut, true);
            box(x, z, 1.76f, .49f, 1.f, 1.09f, stone, true);
            box(x, z + .44f, 1.68f, .016f, .14f, .2f, brass);
            for (float dx : {-.83f, .83f}) {
                box(x + dx, z, .045f, .04f, 1.09f, 1.33f, dark);
                box(x + dx, z, .31f, .04f, 1.27f, 1.64f, dark);
                box(x + dx, z, .018f, .018f, ceiling - .56f, ceiling, brass);
            }
            box(x, z, 1.54f, .1f, ceiling - .68f, ceiling - .56f, brass);
            box(x, z, 1.48f, .08f, ceiling - .71f, ceiling - .68f, stone);
        }
    }
    for (float sign : {-1.f, 1.f}) {
        const float x = (sign > 0 ? b.max.x : b.min.x) - sign * .94f;
        for (float z = b.max.y - 2.6f; z > b.min.y + 2.4f; z -= 6.f) {
            if (!reserve(x, z, .72f, 2.35f)) continue;
            box(x, z, .42f, 1.42f, 0, .28f, dark, true);
            box(x + sign * .36f, z, .105f, 1.42f, .28f, .98f, cloth, true);
            for (int i = -1; i <= 1; ++i)
                box(x - sign * .09f, z + i * .93f, .36f, .45f, .28f, .49f, cloth, true);
            box(x, z - 1.96f, .29f, .29f, 0, .58f, stone, true);
            box(x, z - 1.96f, .37f, .37f, .58f, 1.27f, leaves);
            box(x, z - 1.96f, .22f, .22f, 1.27f, 1.61f, leaves);
        }
    }
}

} // namespace gen
