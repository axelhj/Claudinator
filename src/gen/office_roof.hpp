#pragma once

#include "gen/building.hpp"

namespace gen {

// The stairwell, cut in the roof deck and collision shell use the same local coordinates.
inline Footprint stairFootprint(Footprint core, bool house, std::uint64_t seed, float rise = 0) {
    const auto key = rng::hash(seed, 0x517);
    const bool right = key % 2;
    const float landing = house ? 1.65f : 1.28f;
    const float width = house ? 1.22f : 1.57f;
    const float length = std::min(house ? 5.2f : std::clamp(rise * 1.48f, 6.7f, 9.65f), core.size().y - landing - 1.45f);
    const float slack = std::max(0.f,core.size().y-length-landing-1.45f);
    const float inset = std::min(.75f + .37f*float(key/2%4),core.size().x*.18f);
    const float x = right ? core.max.x-inset-width : core.min.x+inset;
    const glm::vec2 at(x,core.min.y+landing+slack*(.12f+.21f*float(key/8%4)));
    return {at,at+glm::vec2(width,length)};
}

inline bool accessibleRoof(const OfficeParams& office) {
    return !(office.facade.frenchBalconies && office.seed % 3 == 0);
}

inline Footprint annexStairs(Footprint office, bool flex, bool right, float crossAisle) {
    const float x = flex || right ? office.min.x + .44f : office.max.x - 2.96f;
    const float landing = flex ? 1.6f : 1.48f;
    const float setback = flex ? .65f : crossAisle + .67f;
    return {{x, office.min.y + landing}, {x + 2.52f, office.max.y - setback}};
}

inline Footprint hallStairs(Footprint hall) {
    const float x = hall.max.x - .68f;
    const float z = hall.min.y + 1.74f;
    const float front = std::min(3.65f, std::max(1.8f, hall.size().y - 9.5f));
    return {{x - 2.84f, z}, {x, std::min(z + 8.6f, hall.max.y - front)}};
}

inline float crownParapet(Crown crown) {
    if (crown == Crown::Pyramid) return 0;
    return crown == Crown::Flat ? 1.5f : crown == Crown::Mast ? 1.2f : 1.f;
}

struct RoofPart {
    LocalBox bounds;
    Surface finish;
};

inline std::vector<RoofPart> roofEntry(Footprint stairs, float h, bool returning = false) {
    const auto lo = stairs.min, hi = stairs.max;
    constexpr Surface stucco{Material::TrimPaint,{.71f,.69f,.63f}};
    constexpr Surface cap{Material::Aluminum,{.18f,.22f,.23f}};
    std::vector<RoofPart> parts{
        {{{lo.x-.15f,h,lo.y-.15f},{lo.x,h+2.55f,hi.y+.15f}},stucco},
        {{{hi.x,h,lo.y-.15f},{hi.x+.15f,h+2.55f,hi.y+.15f}},stucco},
        {{{lo.x,h,lo.y-.15f},{hi.x,h+2.55f,lo.y}},stucco},
        {{{lo.x,h+2.22f,hi.y},{hi.x,h+2.55f,hi.y+.15f}},stucco},
        {{{lo.x-.25f,h+2.55f,lo.y-.25f},{hi.x+.25f,h+2.71f,hi.y+.25f}},cap},
        {{{lo.x,h,hi.y},{lo.x+.1f,h+2.22f,hi.y+.18f}},cap},
        {{{hi.x-.1f,h,hi.y},{hi.x,h+2.22f,hi.y+.18f}},cap},
        {{{lo.x-.12f,h+2.22f,hi.y+.15f},{hi.x+.12f,h+2.3f,hi.y+.68f}},cap}
    };
    if (returning) {
        // The descending half must be guarded from the roof landing.
        for (auto& part : parts) {
            auto& box = part.bounds;
            const float z = box.min.z;
            box.min.z = lo.y + hi.y - box.max.z;
            box.max.z = lo.y + hi.y - z;
        }
        parts.push_back({{{lo.x, h, lo.y - .1f}, {stairs.centre().x, h + 2.22f, lo.y}}, stucco});
        parts.push_back({{{stairs.centre().x - .05f, h, lo.y}, {stairs.centre().x + .05f, h + 1.1f, hi.y - 1.19f}}, cap});
    }
    return parts;
}

inline void drawEntry(MeshBuilder& m, Footprint stair, float h, bool returning, int lod) {
    for (const auto& part : roofEntry(stair, h, returning)) {
        const auto& b = part.bounds;
        m.surface = part.finish;
        m.box((b.min + b.max) * .5f, (b.max - b.min) * .5f, b.min.y == h ? kNoBottom : kAllFaces);
    }
    if (lod) return;
    const auto mid = stair.centre();
    const float z = returning ? stair.min.y - .23f : stair.max.y + .23f;
    const float x = returning ? (mid.x + stair.max.x) * .5f : mid.x;
    m.surface = {Material::Aluminum, {.22f, .25f, .28f}};
    m.box({x, h + 2.19f, z}, {.38f, .035f, .095f});
    m.surface = {Material::Lamp, {1.f, .91f, .71f}};
    m.box({x, h + 2.135f, z}, {.32f, .032f, .073f});
    if (returning) {
        const float u = (mid.x + stair.min.x) * .5f;
        m.surface = {Material::TrimPaint, {.055f, .23f, .22f}};
        m.box({u, h + 1.52f, z + .11f}, {.29f, .26f, .022f});
        m.surface = {Material::TrimPaint, {.98f, .99f, .9f}};
        for (int i = 0; i < 4; ++i)
            m.box({u - .15f + .1f * i, h + 1.36f + .045f * i, z + .08f}, {.05f, .046f + .045f * i, .012f});
    }
    for (float edge : {-1.f, 1.f}) {
        const float dx = mid.x + edge * (stair.size().x * .5f + .16f);
        m.surface = {Material::Aluminum, {.18f, .22f, .25f}};
        m.box({dx, h + 1.74f, mid.y}, {.018f, .39f, .69f});
        m.surface = {Material::Aluminum, {.53f, .57f, .58f}};
        for (int i = 0; i < 7; ++i)
            m.box({dx + edge * .041f, h + 1.44f + .1f * i, mid.y}, {.03f, .025f, .65f});
        m.box({dx, h + .11f, mid.y}, {.024f, .11f, stair.size().y * .5f});
    }
}

inline LocalBox roofUnit(Footprint box, Footprint stairs, float h) {
    auto c = box.max - glm::vec2(2.6f,3.2f);
    if (stairs.centre().x > box.centre().x) c.x = box.min.x + 2.6f;
    return {{c.x-1.25f,h,c.y-.85f},{c.x+1.25f,h+1.4f,c.y+.85f}};
}

// Keep the rooftop plant and mast on the wider side of the stair enclosure.
inline LocalBox towerPlant(Footprint box, Footprint stair, float h, Crown crown) {
    const bool left = stair.centre().x > box.centre().x;
    const float edge = left ? box.min.x : box.max.x;
    const float near = left ? stair.min.x : stair.max.x;
    const float x = (edge + near) * .5f;
    const float w = std::min(5.f, std::abs(edge - near) * .5f - 1.08f);
    const float z = box.centre().y, d = std::min(5.f, box.size().y * .26f);
    return {{x - w, h, z - d}, {x + w, h + (crown == Crown::Flat ? 5.f : 4.f), z + d}};
}
} // namespace gen
