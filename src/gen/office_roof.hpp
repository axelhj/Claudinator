#pragma once

#include "gen/building.hpp"

namespace gen {

// The stairwell, cut in the roof deck and collision shell use the same local coordinates.
inline Footprint stairFootprint(Footprint core, bool house, std::uint64_t seed) {
    const auto key = rng::hash(seed, 0x517);
    const bool right = key % 2;
    const float landing = house ? 1.65f : 1.28f;
    const float width = house ? 1.22f : 1.57f;
    const float length = std::min(house ? 5.2f : 6.7f, core.size().y - landing - 1.45f);
    const float slack = std::max(0.f,core.size().y-length-landing-1.45f);
    const float inset = std::min(.75f + .37f*float(key/2%4),core.size().x*.18f);
    const float x = right ? core.max.x-inset-width : core.min.x+inset;
    const glm::vec2 at(x,core.min.y+landing+slack*(.12f+.21f*float(key/8%4)));
    return {at,at+glm::vec2(width,length)};
}

inline bool accessibleRoof(const OfficeParams& office) {
    return !office.shops && !office.waterTank && office.front == 0 && office.facade.floors > 1 &&
           office.box.size().x > 9.f && office.box.size().y > 11.f && rng::hash(office.seed, 0xA115) % 5 < 3;
}

struct RoofPart {
    LocalBox bounds;
    Surface finish;
};

inline std::vector<RoofPart> roofEntry(Footprint stairs, float h) {
    const auto lo = stairs.min, hi = stairs.max;
    constexpr Surface stucco{Material::TrimPaint,{.71f,.69f,.63f}};
    constexpr Surface cap{Material::Aluminum,{.18f,.22f,.23f}};
    return {
        {{{lo.x-.15f,h,lo.y-.15f},{lo.x,h+2.55f,hi.y+.15f}},stucco},
        {{{hi.x,h,lo.y-.15f},{hi.x+.15f,h+2.55f,hi.y+.15f}},stucco},
        {{{lo.x,h,lo.y-.15f},{hi.x,h+2.55f,lo.y}},stucco},
        {{{lo.x,h+2.22f,hi.y},{hi.x,h+2.55f,hi.y+.15f}},stucco},
        {{{lo.x-.25f,h+2.55f,lo.y-.25f},{hi.x+.25f,h+2.71f,hi.y+.25f}},cap},
        {{{lo.x,h,hi.y},{lo.x+.1f,h+2.22f,hi.y+.18f}},cap},
        {{{hi.x-.1f,h,hi.y},{hi.x,h+2.22f,hi.y+.18f}},cap},
        {{{lo.x-.12f,h+2.22f,hi.y+.15f},{hi.x+.12f,h+2.3f,hi.y+.68f}},cap}
    };
}

inline LocalBox roofUnit(Footprint box, Footprint stairs, float h) {
    auto c = box.max - glm::vec2(2.6f,3.2f);
    if (stairs.centre().x > box.centre().x) c.x = box.min.x + 2.6f;
    return {{c.x-1.25f,h,c.y-.85f},{c.x+1.25f,h+1.4f,c.y+.85f}};
}

}
