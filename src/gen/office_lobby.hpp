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
    const float ceiling = p.floors.front().top - y - .16f;
    const bool grand = ceiling > 5.25f && std::min(b.size().x, b.size().y) > 16.f;
    const Surface light{Material::TrimPaint, {2.35f, 2.04f, 1.65f}};
    const Surface marble{Material::Paving, {.91f, .854f, .77f}};
    const auto walnut = grand && !style.timber ? marble : style.panel;
    constexpr Surface stone{Material::TrimPaint, {.80f, .77f, .68f}};
    const Surface brass = grand ? Surface{Material::Aluminum, {.72f, .62f, .48f}} : style.metal;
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
    const auto cladding = [&](float cx, float z, float half) {
        const int n = int(std::ceil(half * 2 / (style.timber ? .17f : .91f)));
        const float pitch = half * 2 / n;
        box(cx, z, half, .04f, 0, ceiling, dark, true);
        for (int i = 0; i < n; ++i) {
            const float dx = (i + .5f) * pitch - half;
            Surface panel = walnut;
            panel.tint *= .93f + float(rng::hash(p.seed, i) % 13) * .012f;
            box(cx + dx, z + .055f, pitch * .5f - .009f, .022f, .13f, ceiling - .18f, panel);
        }
        if (grand) {
            for (float h = ceiling - .52f; h > ceiling * .56f; h -= .39f)
                box(cx, z + .11f, half, .04f, h, h + .037f, brass);
            box(cx, z + .15f, half, .13f, ceiling - .43f, ceiling - .37f, light);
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
            if (grand) {
                // Return the finish around the exposed end of the stair.
                const float sign = cx > x ? 1.f : -1.f;
                const float edge = cx + sign * (half + .034f);
                const float depth = p.stairs->size().y + .12f;
                const float mid = z - depth * .5f;
                box(edge, mid, .033f, depth * .5f, 0, ceiling, walnut);
                box(edge + sign * .04f, mid, .032f, depth * .5f, .05f, .19f, brass);
                for (float h = ceiling - .52f; h > ceiling * .56f; h -= .39f)
                    box(edge + sign * .06f, mid, .04f, depth * .5f, h, h + .037f, brass);
                box(edge + sign * .075f, mid, .06f, depth * .5f, ceiling - .43f, ceiling - .37f, light);
                // A low upholstered bench on the long blank wall, away from
                // the turning space at the stair mouth.
                const float clearance = sign > 0 ? b.max.x - edge : edge - b.min.x;
                if (clearance > 4.f && !p.atrium) {
                    const float u = edge + sign * .44f;
                    used.push_back({{u - 1.54f, mid - 2.6f}, {u + 1.54f, mid + 2.6f}});
                    box(u, mid, .39f, 1.91f, 0, .34f, walnut, true);
                    for (int j = -2; j <= 2; ++j)
                        box(u, mid + j * .76f, .4f, .37f, .34f, .49f, cloth, true);
                    box(edge + sign * .125f, mid, .082f, 1.9f, .49f, .95f, cloth, true);
                }
            }
            box(cx, z + .129f, half, .012f, .14f, .21f, brass);
            box(cx, z + .14f, .78f, .02f, .96f, 2.26f, dark);
            for (int i = 0; i < 4; ++i)
                box(cx - .39f + .26f * i, z + .18f, .13f, .02f, 1.2f, 1.4f + .2f * i, brass);
        }
        if (grand) {
            box(x, z + .23f, 1.23f, .075f, 2.72f, ceiling - .16f, walnut);
            for (float h = ceiling - .52f; h > ceiling * .56f; h -= .39f)
                box(x, z + .34f, 1.23f, .04f, h, h + .037f, brass);
            for (float side : {-1.f, 1.f}) {
                box(x + side * .99f, z + .16f, .24f, .024f, 0, 2.72f, brass);
                box(x + side * .764f, z + .2f, .018f, .025f, 0, 2.32f, light);
            }
            box(x, z + .24f, .77f, .08f, 2.31f, 2.36f, light);
            box(x + .96f, z + .21f, .085f, .025f, .98f, 1.33f, dark);
            for (float h : {1.06f, 1.23f}) box(x + .96f, z + .25f, .034f, .02f, h, h + .04f, light);
        } else box(x, z + 1.2f, 1.45f, 1.f, .002f, .018f, dark);
        box(x, z + .26f, 1.35f, .26f, ceiling - .23f, ceiling, walnut);
        box(x, z + .36f, 1.18f, .045f, ceiling - .26f, ceiling - .23f, brass);
        for (float side : {-1.f, 1.f}) {
            box(x + side * 1.25f, s.centre().y, .02f, 1.25f, 0, ceiling, walnut);
            box(x + side * 1.17f, z + .17f, .035f, .02f, 0, ceiling - .23f, brass);
        }
    }
    const float side = p.stairs && p.stairs->centre().x > b.centre().x ? -1.f : 1.f;
    bool reception = false;
    if (grand) {
        // Align the reception backdrop with the lift front and turn its
        // ends into the room. Keep the route behind the counter open.
        const float rear = p.shaft ? p.shaft->max.y : b.centre().y;
        for (float sign : {side, -side}) {
            if (reception) break;
            const float edge = sign > 0 ? b.max.x : b.min.x;
            const float width = std::clamp(b.size().x * .124f, 2.36f, 4.5f);
            for (float x : {axis + sign * (width + 2.5f), edge - sign * (width + 1.36f)}) {
                const float z = rear + 2.07f;
                if (!reserve(x, rear + 1.3f, width + .05f, 1.41f)) continue;
                reception = true;
                out.reception = {x, z + .43f, width - .53f, 1.07f};
                cladding(x, rear, width);
                if (p.shaft && !p.atrium && sign == side) {
                    const float start = axis + sign * 1.23f, stop = x - sign * width;
                    const float mid = (start + stop) * .5f, half = sign * (stop - start) * .5f;
                    if (half > .5f && half < 4.f) {
                        box(mid, rear + .085f, half, .19f, 2.85f, ceiling, walnut);
                        box(mid, rear + .085f, half, .2f, 2.8f, 2.85f, brass);
                        box(mid, rear + .15f, half - .12f, .035f, 2.77f, 2.8f, light);
                        for (float h = ceiling - .52f; h > ceiling * .56f; h -= .39f)
                            box(mid, rear + .31f, half, .04f, h, h + .037f, brass);
                    }
                }
                for (float k : {-1.f, 1.f}) {
                    box(x + k * (width - .065f), rear + .28f, .065f, .2f, 0, ceiling, brass);
                    box(x + k * .92f, z, .055f, .035f, 1.05f, 1.28f, dark);
                    box(x + k * .92f, z, .29f, .034f, 1.2f, 1.47f, dark);
                }
                box(x, z, width - .53f, .43f, 0, .98f, marble, true);
                box(x, z, width - .47f, .49f, .98f, 1.065f, stone, true);
                box(x, z + .445f, width - .54f, .016f, .06f, .17f, brass);
                box(x, z + .45f, width - .58f, .02f, .93f, .968f, light);
                for (int i = -2; i <= 2; ++i) {
                    const float h = 2.68f - .17f * std::abs(i);
                    box(x + .25f * i, rear + .125f, .094f, .048f, 1.86f, h, brass);
                }
                break;
            }
        }
        for (float k : {-1.f, 1.f}) {
            const float edge = k > 0 ? b.max.x : b.min.x;
            for (float x : {axis + k * 4.45f, edge - k * 1.62f}) {
                const float z = b.max.y - 3.14f;
                if (!reserve(x, z, .85f, .85f)) continue;
                box(x, z, .61f, .61f, .05f, .76f, marble, true);
                box(x, z, .55f, .55f, 0, .08f, brass);
                box(x, z, .58f, .58f, .76f, .81f, dark);
                out.trees.push_back({x, y + .81f, z});
                break;
            }
        }
        const int strips = std::clamp(int(b.size().x / 2.55f), 4, 18);
        for (int i = 0; i < strips; ++i) {
            const float x = b.min.x + (i + .5f) * b.size().x / strips;
            const auto track = [&](float a, float d) {
                if (d - a < .55f) return;
                box(x, (a + d) * .5f, .092f, (d - a) * .5f, ceiling - .075f, ceiling, dark);
                for (float z = a + .46f; z < d - .32f; z += 1.48f)
                    box(x, z, .046f, .16f, ceiling - .105f, ceiling - .075f, light);
            };
            float a = b.min.y;
            std::vector<Footprint> gaps;
            for (const auto& cut : {p.stairs, p.atrium, p.shaft})
                if (cut && x > cut->min.x - .2f && x < cut->max.x + .2f) gaps.push_back(*cut);
            std::sort(gaps.begin(), gaps.end(), [](auto l, auto r) { return l.min.y < r.min.y; });
            for (auto cut : gaps) {
                track(a, cut.min.y - .16f);
                a = std::max(a, cut.max.y + .16f);
            }
            track(a, b.max.y);
        }
    }
    for (float sign : {side, -side}) {
        for (float z : {p.shaft ? p.shaft->max.y : b.centre().y, b.max.y - 3.f, b.centre().y}) {
            if (reception) break;
            const float edge = sign > 0 ? b.max.x : b.min.x;
            const float x = edge - sign * std::clamp(b.size().x * .24f, 2.f, 7.f);
            if (!reserve(x, z, 1.84f, 1.35f)) continue;
            reception = true;
            out.reception = {x, z + .43f, 1.68f, 1.09f};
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
