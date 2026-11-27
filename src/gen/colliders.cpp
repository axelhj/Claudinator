#include "gen/colliders.hpp"

#include "gen/building.hpp"
#include "gen/cell.hpp"
#include "gen/parking.hpp"
#include "gen/road_mesh.hpp"
#include "gen/rural.hpp"
#include "gen/terrain_mesh.hpp"
#include "gen/vegetation.hpp"
#include "gen/yard.hpp"

#include <algorithm>
#include <cmath>

namespace gen {

namespace {

// The building's main body (no porch) and its height above the pad, from its LOD2 mesh.
ColliderBox bodyBox(const Placement& p) {
    const BuildingParams params = randomBuilding(p.type, p.seed, p.lot, 0);
    Footprint f = footprintOf(params);
    if (p.type == BuildingType::Victorian) f = params.victorian.box;
    std::vector<Vertex> v;
    MeshBuilder m(v);
    generateBuilding(m, params, 2);
    float top = 3.0f;
    for (const Vertex& x : v) top = std::max(top, x.pos.y);

    const glm::vec2 c = f.centre(), r(p.forward.y, -p.forward.x);
    const glm::vec2 xz = p.centre + r * c.x + p.forward * c.y;
    const float bottom = p.footing, height = p.base + top - bottom;
    ColliderBox b;
    b.centre = {xz.x, bottom + height * 0.5f, xz.y};
    b.half = {f.size().x * 0.5f, height * 0.5f, f.size().y * 0.5f};
    b.forward = p.forward;
    return b;
}

// A hedge or wall block along its panel.
ColliderBox wallBox(const FencePanel& f) {
    const glm::vec3 d = f.b - f.a;
    const float len = glm::length(glm::vec2(d.x, d.z));
    ColliderBox b;
    b.centre = (f.a + f.b) * 0.5f + glm::vec3(0.0f, f.height * 0.5f - 0.2f, 0.0f);
    b.half = {f.width * 0.5f, f.height * 0.5f + 0.2f, len * 0.5f};
    b.forward = glm::vec2(d.x, d.z) / std::max(len, 1e-3f);
    return b;
}

}  // namespace

bool plantPost(Model m, float& radius, float& height) {
    if (m <= Model::LiveOakB || (m >= Model::PineA && m <= Model::PineC)) radius = 0.3f, height = 3.0f;
    else if (m >= Model::PalmA && m <= Model::PalmC) radius = 0.2f, height = 4.0f;
    else if (m >= Model::BushA && m <= Model::AzaleaB) radius = 0.55f, height = 0.9f;
    else return false;  // palmettos, grass, cars
    return true;
}

CellColliders cellColliders(const town::Plan& plan, grid::CellCoord cell) {
    CellColliders c;
    c.cell = cell;
    std::vector<Vertex> v;
    addTerrain(v, plan.island(), cell, 0);
    addRoads(v, plan, cell, 0);
    c.triangles.reserve(v.size());
    for (const Vertex& x : v) c.triangles.push_back(x.pos);
    const std::vector<Placement> buildings = planCell(plan, cell);
    for (const Placement& p : buildings) c.boxes.push_back(bodyBox(p));
    c.cars = parkCars(plan, cell, buildings);

    // Fences as at LOD 0 (the mesh made on the way is LOD 1's, thrown away).
    std::vector<FencePanel> panels;
    v.clear();
    MeshBuilder m(v);
    addRuralFences(m, plan, cell, 1, &panels);
    for (const Placement& p : buildings)
        if (p.plot >= 0) addPlotFences(m, plan, cell, plan.plots()[std::size_t(p.plot)], 1, &panels);
    for (const FencePanel& f : panels)
        if (f.solid) c.boxes.push_back(wallBox(f));
        else c.panels.push_back(f);

    const Instances plants = plantCell(plan, cell, 0);
    for (const InstanceGroup& g : plants.groups) {
        float radius = 0.0f, height = 0.0f;
        if (!plantPost(g.model, radius, height)) continue;
        for (std::uint32_t i = g.first; i < g.first + g.count; ++i) {
            const Instance& in = plants.data[i];
            c.posts.push_back({in.pos, radius * in.scale, height * in.scale});
        }
    }
    return c;
}

}  // namespace gen
