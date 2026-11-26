#include "gen/colliders.hpp"

#include "gen/building.hpp"
#include "gen/car.hpp"
#include "gen/cell.hpp"
#include "gen/parking.hpp"
#include "gen/road_mesh.hpp"
#include "gen/terrain_mesh.hpp"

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

}  // namespace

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
    for (const Plant& car : parkCars(plan, cell, buildings)) {  // parked cars: static boxes
        const glm::vec3 h = carHalfExtents(car.model);
        c.boxes.push_back({car.pos + glm::vec3(0.0f, h.y, 0.0f), h,
                           {std::sin(car.yaw), std::cos(car.yaw)}});
    }
    return c;
}

}  // namespace gen
