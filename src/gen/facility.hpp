#pragma once

#include "gen/airfield.hpp"
#include "gen/placement.hpp"

namespace gen {

inline Placement barracks(glm::dvec2 at, glm::dvec2 facing, std::uint64_t seed) {
    Placement p;
    p.facility = Facility::Barracks;
    p.centre = glm::vec2(at);
    p.forward = p.walk.front = glm::vec2(facing);
    p.footprint = {{-8.5f,-4.8f},{8.5f,4.8f}};
    p.lot = p.footprint.inset(-2.f);
    p.seed = seed;
    return p;
}

inline void baseBarracks(const town::Plan& plan, grid::CellCoord cell, std::vector<Placement>& out) {
    for (const auto& a : plan.airfields()) if (a.military)
        for (const auto site : barracksOf(a)) {
            const auto at = a.at(site.x,site.y);
            if (grid::cellAt(at.x,at.y) != cell) continue;
            const auto seed = rng::hash(plan.seed(),0xBA44,int(at.x),int(at.y));
            auto p = barracks(at - grid::cellOrigin(cell),-a.side,seed);
            p.base = float(a.height) + kApronLift;
            p.footing = p.base - .5f;
            out.push_back(p);
        }
}

inline BuildingParams facilityModel(const Placement& placement) {
    BuildingParams b;
    auto& p = b.office;
    p.box = placement.footprint;
    p.seed = placement.seed;
    p.facility = placement.facility;
    const bool news = p.facility == Facility::Newsroom;
    p.style = news ? OfficeStyle::Ribbon : OfficeStyle::Punched;
    p.hvac = 0;
    p.parapet = news ? .9f : 0.f;
    auto& f = p.facade;
    f.seed = p.seed;
    f.floors = 2;
    f.groundHeight = news ? 4.2f : 3.2f;
    f.floorHeight = news ? 4.2f : 3.05f;
    f.corner = .45f;
    f.bay = (p.box.size().x - 2.f*f.corner) / 5.f;
    f.door = true;
    f.doorSpec.width = news ? 1.55f : 1.28f;
    if (!news) f.doorSpec.frameSurface = {Material::TrimPaint,{.18f,.24f,.18f}};
    f.a = defaultWindow(news ? WindowKind::Ribbon : WindowKind::Casement);
    f.a.height = news ? 2.15f : 1.52f;
    f.a.sill = news ? .83f : .89f;
    f.a.glass = Glass::Office;
    f.b = f.a;
    f.wall = f.groundWall = {Material::Brick,news ? glm::vec3(.62f,.36f,.3f) : glm::vec3(.51f,.43f,.32f)};
    return b;
}

} // namespace gen
