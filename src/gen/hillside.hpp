#pragma once

#include "gen/cell.hpp"
#include "gen/cottage.hpp"
#include "gen/interior.hpp"
#include "terrain.hpp"

namespace gen {


inline bool fitEntrance(const terrain::Island& land, glm::dvec2 origin, Placement& p, float plotFront) {
    if (p.type == BuildingType::Shed || p.type == BuildingType::Barn) return true;
    const auto plan = interiorPlan(p,origin);
    if (!plan) return true;
    glm::vec3 start = plan->door;
    if (p.type == BuildingType::Civic) {
        const auto steps = civicBoxes(randomBuilding(p.type, p.seed, p.lot, 0).civic);
        for (const auto& box : steps)
            if (box.max.z > start.z && box.max.y <= plan->door.y)
                start = {start.x, box.max.y, box.max.z};
    }
    if (p.type == BuildingType::Victorian) {
        const auto porch = porchBoxes(randomBuilding(p.type,p.seed,p.lot,0).victorian);
        for (const auto& part : porch) {
            if (part.min.y > .001f || part.max.z <= start.z) continue;
            start.z = part.max.z;
            start.y = part.max.y;
        }
    }
    if (p.cottage) start = {start.x, kGalleryTop, p.footprint.max.y};
    p.entry.start = start;
    if (!p.cottage && p.base-p.footing < .79f && p.type != BuildingType::Victorian) return true;
    const auto ground = [&](float distance, float offset = 0.f) {
        const auto q = plan->world(start+glm::vec3(offset,0,distance));
        return float(land.ground({q.x,q.z}))-p.base;
    };
    float rise = start.y-ground(.3f);
    if (rise < (p.cottage ? .18f : .29f)) return true;
    const int limit = std::clamp(int((plotFront-start.z+.25f)/.3f),1,18);
    int count = std::clamp(int(std::ceil(rise/.19f))-1,1,limit);
    while (count < limit && start.y-ground(count*.3f) > (count+1)*.22f) ++count;
    rise = start.y-ground(count*.3f);
    if (rise < (p.cottage ? .18f : .25f)) return true;
    float step = rise/(count+1);
    if (step > .31f) return false;
    if (p.cottage) {
        // Clear the uphill edge of the draped path as well as its centre.
        const float edge = std::max(ground(count*.3f,-.76f),ground(count*.3f,.76f));
        const float clearance = (start.y-edge-.065f)/count;
        const float minRise = std::max(.055f,(rise-.28f)/count);
        step = std::min(step,std::max(minRise,clearance));
    }
    start.y -= step;
    p.entry = {start,count,step};
    return true;
}

inline bool fitPad(const terrain::Island& island, glm::dvec2 origin, Placement& p, float plotFront = 0) {
    const Footprint& f = p.footprint;
    const glm::vec2 right(p.forward.y, -p.forward.x);
    const glm::vec2 span = f.size();
    if (!(span.x > 0.0f && span.y > 0.0f)) return false;
    const glm::ivec2 n = glm::max(glm::ivec2(1), glm::ivec2(glm::ceil(span / (p.cottage ? 2.f : float(grid::kTileSize)))));
    float lo = 1e9f, hi = -1e9f;
    for (int j = 0; j <= n.y; ++j)
        for (int i = 0; i <= n.x; ++i) {
            const glm::vec2 q = glm::mix(f.min, f.max, glm::vec2(i, j) / glm::vec2(n));
            const glm::vec2 xz = p.centre + right * q.x + p.forward * q.y;
            const float g = float(island.ground(origin + glm::dvec2(xz)));
            if (!std::isfinite(g)) return false;
            lo = std::min(lo, g), hi = std::max(hi, g);
        }
    if (lo < kMinPadGround || hi - lo > kMaxPadDrop) return false;
    p.base = hi + (p.stone == StoneHouse::Brownstone ? .61f : p.stone == StoneHouse::Limestone ? .29f : .08f);
    p.footing = lo - 0.5f;
    return fitEntrance(island, origin, p, std::max(p.lot.max.y, plotFront));
}

inline void drawApproach(MeshBuilder& m, const Placement& p) {
    for (int i = 0; i < p.entry.count; ++i) {
        const auto b = p.entry.step(i);
        m.surface = p.cottage ? Surface{Material::FloorBoards,{.72f,.52f,.37f}}
                              : Surface{Material::Concrete,{.66f,.64f,.6f}};
        m.box((b.min+b.max)*.5f+glm::vec3(0,p.base,0),(b.max-b.min)*.5f,kNoBottom);
        m.surface = {Material::TrimPaint,{.82f,.79f,.72f}};
        m.box({p.entry.start.x,p.base+b.max.y-.028f,b.max.z},{.775f,.026f,.035f});
    }
}

}
