#pragma once

#include "gen/interior.hpp"
#include "terrain.hpp"

namespace gen {

// Continue the front landing down to the actual ground. Avoid extending the flight into a street.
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
    p.entry.start = start;
    if (p.base-p.footing < .79f && p.type != BuildingType::Victorian) return true;
    const auto ground = [&](float distance) {
        const auto q = plan->world(start+glm::vec3(0,0,distance));
        return float(land.ground({q.x,q.z}))-p.base;
    };
    float rise = start.y-ground(.3f);
    if (rise < .29f) return true;
    const int limit = std::clamp(int((plotFront-start.z+.25f)/.3f),1,18);
    int count = std::clamp(int(std::ceil(rise/.19f))-1,1,limit);
    while (count < limit && start.y-ground(count*.3f) > (count+1)*.22f) ++count;
    rise = start.y-ground(count*.3f);
    if (rise < .25f) return true;
    const float step = rise/(count+1);
    if (step > .31f) return false;
    start.y -= step;
    p.entry = {start,count,step};
    return true;
}

inline void drawApproach(MeshBuilder& m, const Placement& p) {
    for (int i = 0; i < p.entry.count; ++i) {
        const auto b = p.entry.step(i);
        m.surface = {Material::Concrete,{.66f,.64f,.6f}};
        m.box((b.min+b.max)*.5f+glm::vec3(0,p.base,0),(b.max-b.min)*.5f,kNoBottom);
        m.surface = {Material::TrimPaint,{.82f,.79f,.72f}};
        m.box({p.entry.start.x,p.base+b.max.y-.028f,b.max.z},{.775f,.026f,.035f});
    }
}

}
