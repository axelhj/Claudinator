#pragma once

#include "gen/interior.hpp"
#include "rng.hpp"

namespace gen {

struct OfficeFinishes {
    Surface panel, metal, carpet;
    bool timber;
};

inline OfficeFinishes officeStyle(const InteriorPlan& p) {
    switch (rng::hash(p.seed, 0xC1AD) % 3) {
        case 0: return {{Material::TrimPaint, {.36f, .177f, .09f}}, {Material::Aluminum, {.82f, .56f, .22f}},
                        {Material::Cloth, {.115f, .23f, .235f}}, true};
        case 1: return {{Material::TrimPaint, {.74f, .71f, .63f}}, {Material::Aluminum, {.37f, .29f, .19f}},
                        {Material::Cloth, {.23f, .21f, .20f}}, false};
        default: return {{Material::TrimPaint, {.24f, .28f, .32f}}, {Material::Aluminum, {.75f, .78f, .8f}},
                         {Material::Cloth, {.13f, .18f, .26f}}, false};
    }
}

inline Footprint officeCore(const InteriorPlan& p, int index) {
    auto core = *p.stairs;
    const auto include = [&](Footprint box) {
        core.min = glm::min(core.min, box.min);
        core.max = glm::max(core.max, box.max);
    };
    if (p.shaft) include(*p.shaft);
    if (p.atrium && index < p.atriumStoreys) include(*p.atrium);
    return core;
}

inline bool sharedOffice(const InteriorPlan& p, int index) {
    if (!p.stairs || index < 1) return false;
    const auto b = p.floors[index].bounds.inset(.31f);
    const auto core = officeCore(p, index);
    const float wing = std::max(core.min.x - b.min.x, b.max.x - core.max.x);
    // Lease adjacent storeys together in some towers.
    return wing >= 6.1f && b.size().y >= 12.f && rng::hash(p.seed, index / 2, 0x715) % 10 < 6;
}

template<class Furnish>
void officeFloor(InteriorLayout& out, const InteriorPlan& p, int index, Footprint b, Furnish furnish) {
    const auto& f = p.floors[index];
    const auto core = officeCore(p, index);
    const bool shared = sharedOffice(p, index);
    const auto style = officeStyle(p);
    const float y = f.base, h = f.top - y - .16f;
    constexpr Surface black{Material::TrimPaint, {.055f, .067f, .079f}};
    constexpr Surface white{Material::TrimPaint, {.76f, .76f, .72f}};
    constexpr Surface frost{Material::TrimPaint, {.53f, .67f, .695f}};
    constexpr Surface glow{Material::TrimPaint, {2.1f, 1.94f, 1.61f}};
    const auto box = [&](float x0, float x1, float z0, float z1, float lo, float hi, Surface s, bool solid = false) {
        out.parts.push_back({{x0, y + lo, z0}, {x1, y + hi, z1}, s, solid});
    };
    const auto carpet = [&](float x0, float x1, float z0, float z1) {
        box(x0, x1, z0, z1, .003f, .018f, style.carpet);
        for (float x : {x0 + .09f, x1 - .09f})
            box(x, x + .03f, z0, z1, .018f, .032f, style.metal);
    };
    if (p.shaft) {
        const auto& s = *p.shaft;
        const float x = s.centre().x, z = s.max.y;
        carpet(x - 1.22f, x + 1.22f, z + .18f, z + 1.92f);
        box(x - 1.23f, x + 1.23f, z + .15f, z + .25f, h - .21f, h, style.panel);
        box(x - .89f, x + .89f, z + .19f, z + .23f, h - .24f, h - .21f, glow);
    }
    // A continuous clear strip around the core joins the lift and both landings.
    const float wing = std::max(core.min.x - b.min.x, b.max.x - core.max.x);
    const float gap = shared ? 2.15f : std::clamp(wing - 2.44f, 1.22f, 1.55f);
    const float left = std::max(b.min.x, core.min.x - gap);
    const float right = std::min(b.max.x, core.max.x + gap);
    out.rooms.push_back({shared ? RoomUse::Hall : RoomUse::Work, {{left, b.min.y}, {right, b.max.y}}});
    for (float side : {-1.f, 1.f}) {
        const float x = side < 0 ? left : right;
        const float outer = side < 0 ? b.min.x : b.max.x;
        const float width = std::abs(x - outer);
        if (width < 2.4f) continue;
        const bool suites = shared && width >= 3.9f;
        const bool boardroom = !shared && width >= 4.3f && b.size().y > 11.f &&
                               side == (core.centre().x < b.centre().x ? 1.f : -1.f);
        const int count = suites ? std::clamp(int(b.size().y / 7.f), 2, 5) : boardroom ? 2 : 1;
        if (suites) {
            const float cx = x - side * 1.04f;
            carpet(cx - .83f, cx + .83f, b.min.y, b.max.y);
            box(cx - .085f, cx + .085f, b.min.y, b.max.y, h - .135f, h - .1f, black);
            box(cx - .048f, cx + .048f, b.min.y, b.max.y, h - .15f, h - .135f, glow);
        }
        for (int i = 0; i < count; ++i) {
            const float a = b.min.y + b.size().y * i / count, d = b.min.y + b.size().y * (i + 1) / count;
            const bool meeting = boardroom && i == 0;
            const bool closed = suites || meeting;
            const float lo = std::min(x, outer), hi = std::max(x, outer);
            if (i) {
                if (boardroom) {
                    box(lo, hi, a - .065f, a + .065f, 0, .65f, style.panel, true);
                    box(lo, hi, a - .025f, a + .025f, .65f, 2.31f, {Material::Glass, {.52f, .68f, .72f}}, true);
                    box(lo, hi, a - .07f, a + .07f, 2.31f, h, white, true);
                    const int bays = int(std::ceil(width / 1.65f));
                    for (int j = 0; j < bays; ++j) {
                        const float post = lo + width * (j + .5f) / bays;
                        box(post - .033f, post + .033f, a - .06f, a + .06f, .65f, 2.31f, black);
                    }
                    for (float line : {1.03f, 1.17f}) box(lo, hi, a - .034f, a + .034f, line, line + .065f, frost);
                } else {
                    box(lo, hi, a - .075f, a + .075f, 0, h, white, true);
                    const float centre = (lo + hi) * .5f;
                    for (float sign : {-1.f, 1.f}) {
                        const float face = a + sign * .1f;
                        box(centre - 1.f, centre + 1.f, face - .02f, face + .02f, 1.34f, 2.25f, black);
                        for (int j = 0; j < 5; ++j) {
                            const float u = centre - .94f + j * .38f, z = face + sign * .04f;
                            box(u, u + .36f, z - .02f, z + .02f, 1.4f, 1.62f + .13f * ((i + j * 2) % 5),
                                j % 2 ? style.metal : frost);
                        }
                    }
                }
                box(lo, hi, a - .09f, a + .09f, 0, .13f, black);
            }
            if (closed) {
                const float door = a + 1.48f;
                const auto panel = [&](float start, float end, float depth, float low, float high, Surface s, bool solid = false) {
                    box(x - depth, x + depth, start, end, low, high, s, solid);
                };
                panel(a, door - .73f, .085f, 0, h, style.panel, true);
                panel(door - .73f, door + .73f, .085f, 2.35f, h, style.panel, true);
                for (float jamb : {door - .73f, door + .73f})
                    panel(jamb - .048f, jamb + .048f, .11f, 0, 2.38f, black, true);
                panel(door - .73f, door + .73f, .11f, 2.31f, 2.38f, black);
                const float face = x - side * .11f;
                box(face - .024f, face + .024f, a + .12f, a + .62f, 1.23f, 1.66f, black);
                for (int k = 0; k <= i; ++k)
                    box(face - .04f, face + .04f, a + .17f + .085f * k, a + .21f + .085f * k, 1.34f, 1.55f, style.metal);
                const float start = door + .73f;
                panel(start, d, .065f, 0, .52f, style.panel, true);
                panel(start, d, .065f, 2.31f, h, white, true);
                panel(start, d, .023f, .52f, 2.31f, {Material::Glass, {.52f, .68f, .72f}}, true);
                for (float z : {1.03f, 1.17f}) panel(start, d, .031f, z, z + .065f, frost);
                const int panes = std::max(1, int(std::ceil((d - start) / 1.75f)));
                for (int k = 1; k <= panes; ++k) {
                    const float u = glm::mix(start, d, float(k) / panes);
                    panel(u - .045f, u, .075f, .52f, 2.31f, black);
                }
                panel(start, d, .08f, .48f, .55f, black);
                panel(start, d, .08f, 2.28f, 2.35f, black);
            }
            // Keep a cross aisle behind each doorway, including the chair backs.
            const float inset = closed ? 1.14f : .12f;
            const Footprint room{{lo + (side > 0 ? inset : 0), a + .18f},
                                 {hi - (side < 0 ? inset : 0), d - .18f}};
            furnish(meeting ? RoomUse::Meeting : RoomUse::Work, room);
        }
    }
    for (float end : {-1.f, 1.f}) {
        const float a = end < 0 ? b.min.y : core.max.y + 2.42f;
        const float d = end < 0 ? core.min.y - 1.8f : b.max.y;
        // The wing corridors continue all the way to the windows.
        if (d - a > 2.9f) {
            if (shared) {
                const float cx = core.centre().x, z = (a + d) * .5f;
                box(cx - 1.46f, cx + 1.46f, z - .4f, z + .4f, 0, .32f, style.panel, true);
                box(cx - 1.5f, cx + 1.5f, z - .42f, z + .42f, .32f, .5f, style.carpet, true);
                for (float sign : {-1.f, 1.f}) {
                    const float x = cx + sign * 1.95f;
                    box(x - .32f, x + .32f, z - .32f, z + .32f, 0, .63f, white, true);
                    for (int k = -1; k <= 1; ++k) {
                        const float u = x + k * .21f;
                        box(u - .14f, u + .14f, z - .2f, z + .2f, .63f, k ? 1.26f : 1.67f,
                            {Material::TrimPaint, {.135f, .32f, .16f}});
                    }
                }
            } else furnish(RoomUse::Work, {{core.min.x, a}, {core.max.x, d}});
        }
    }
    // A separated lift and stair can span the whole floor without occupying
    // the space between them. Fit complete desk bays into the remaining pockets.
    if (out.rooms.size() == 1 && !shared) {
        const auto free = [&](Footprint bay, Footprint obstacle) {
            return glm::any(glm::greaterThanEqual(bay.min, obstacle.max)) ||
                   glm::any(glm::lessThanEqual(bay.max, obstacle.min));
        };
        for (float x = b.min.x; x + 2.6f <= b.max.x; x += 3.9f) {
            for (float z = b.min.y; z + 2.6f <= b.max.y; z += 3.9f) {
                const Footprint bay{{x, z}, {x + 2.6f, z + 2.6f}};
                if (!free(bay, {p.stairs->min - 1.24f, p.stairs->max + 1.24f})) continue;
                if (p.shaft && !free(bay, {p.shaft->min - 1.f, p.shaft->max + glm::vec2(1.f, 2.1f)})) continue;
                if (p.atrium && index < p.atriumStoreys && !free(bay, p.atrium->inset(-1.f))) continue;
                furnish(RoomUse::Work, bay);
            }
        }
    }
}

} // namespace gen
