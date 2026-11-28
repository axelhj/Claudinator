#include "gen/parking.hpp"

#include "gen/car.hpp"
#include "gen/road_mesh.hpp"
#include "rng.hpp"

#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <unordered_set>

namespace gen {

Model pickModel(Rng& r, bool work) {
    const float u = r.uniform();
    if (work) return u < 0.35f ? Model::Van : u < 0.65f ? Model::BoxVan : u < 0.85f ? Model::Suv : Model::Sedan;
    return u < 0.4f ? Model::Sedan : u < 0.6f ? Model::Coupe : u < 0.88f ? Model::Suv : u < 0.94f ? Model::Van : Model::BoxVan;
}

glm::vec3 pickPaint(Rng& r, Model m) {
    static constexpr glm::vec3 kVivid[] = {  // box vans' boxes
        {0.6f, 0.05f, 0.03f}, {0.02f, 0.22f, 0.6f}, {0.75f, 0.42f, 0.02f}, {0.05f, 0.4f, 0.12f},
        {0.42f, 0.05f, 0.35f}, {0.02f, 0.42f, 0.45f}};
    if (m == Model::BoxVan) return r.pick(kVivid);
    static constexpr glm::vec3 kPaints[] = {
        {0.85f, 0.85f, 0.83f}, {0.85f, 0.85f, 0.83f}, {0.02f, 0.02f, 0.02f}, {0.02f, 0.02f, 0.025f},
        {0.5f, 0.52f, 0.55f},  {0.5f, 0.52f, 0.55f},  {0.2f, 0.21f, 0.22f},  {0.45f, 0.03f, 0.03f},
        {0.04f, 0.1f, 0.32f},  {0.05f, 0.16f, 0.09f}, {0.5f, 0.44f, 0.33f},  {0.1f, 0.3f, 0.55f}};
    return r.pick(kPaints) * r.uniform(0.92f, 1.05f);
}

namespace {

constexpr std::uint64_t kSalt = 0xCA55;

std::uint64_t pointKey(glm::dvec2 p) {
    return (std::uint64_t(std::uint32_t(std::int32_t(std::llround(p.x * 100.0)))) << 32) |
           std::uint32_t(std::int32_t(std::llround(p.y * 100.0)));
}

float occupancy(grid::Zone z) {
    switch (z) {
        case grid::Zone::Downtown: return 0.55f;
        case grid::Zone::Office: return 0.4f;
        case grid::Zone::Industrial: return 0.3f;
        case grid::Zone::Residential: return 0.25f;
        default: return 0.1f;
    }
}

// Plant facing world direction `dir` (xz) at world xz `p`, standing at y.
Plant car(Model m, glm::dvec2 p, glm::dvec2 dir, float y, glm::dvec2 origin, glm::vec3 paint) {
    return {m, {float(p.x - origin.x), y, float(p.y - origin.y)}, float(std::atan2(dir.x, dir.y)),
            1.0f, paint};
}

// Road points shared by two or more roads (junctions), keyed to the centimetre.
std::unordered_set<std::uint64_t> junctions(const std::vector<town::Road>& roads) {
    std::unordered_map<std::uint64_t, int> seen;
    for (const town::Road& road : roads) {
        std::unordered_set<std::uint64_t> mine;
        for (const glm::dvec2& p : road.pts) mine.insert(pointKey(p));
        for (const std::uint64_t k : mine) ++seen[k];
    }
    std::unordered_set<std::uint64_t> out;
    for (const auto& [k, n] : seen)
        if (n > 1) out.insert(k);
    return out;
}

void kerbside(std::vector<Plant>& out, const town::Plan& plan, grid::CellCoord cell) {
    const glm::dvec2 origin = grid::cellOrigin(cell);
    const glm::dvec2 lo = origin - 10.0, hi = origin + grid::kCellSize + 10.0;
    const auto& roads = plan.roads().roads;
    std::unordered_set<std::uint64_t> shared;
    bool sharedBuilt = false;
    for (std::size_t ri = 0; ri < roads.size(); ++ri) {
        const town::Road& road = roads[ri];
        if (road.kind != town::RoadKind::Street && road.kind != town::RoadKind::Collector) continue;
        if (road.sidewalk <= 0.0 || road.width < town::kParkingWidth || road.pts.size() < 2) continue;
        glm::dvec2 rlo(1e18), rhi(-1e18);
        for (const glm::dvec2& p : road.pts) rlo = glm::min(rlo, p), rhi = glm::max(rhi, p);
        if (rhi.x < lo.x || rlo.x > hi.x || rhi.y < lo.y || rlo.y > hi.y) continue;
        if (!sharedBuilt) shared = junctions(roads), sharedBuilt = true;

        // Arc length at each point, and how much road each point keeps free round it:
        // junctions and ends kJunctionClear (a cul-de-sac bulb more), sharp bends a little.
        const std::size_t n = road.pts.size();
        std::vector<double> at(n, 0.0), clear(n, 0.0);
        for (std::size_t i = 1; i < n; ++i) at[i] = at[i - 1] + glm::length(road.pts[i] - road.pts[i - 1]);
        for (std::size_t i = 0; i < n; ++i) {
            if (i == 0 || i + 1 == n || shared.contains(pointKey(road.pts[i]))) {
                clear[i] = i + 1 == n && road.deadEnd ? 18.0 : kJunctionClear;
                continue;
            }
            const glm::dvec2 d0 = glm::normalize(road.pts[i] - road.pts[i - 1]);
            const glm::dvec2 d1 = glm::normalize(road.pts[i + 1] - road.pts[i]);
            if (glm::dot(d0, d1) < std::cos(0.35)) clear[i] = 6.0;
        }
        const int slots = int(at.back() / kKerbSlot);
        std::size_t j = 0;
        for (int k = 0; k < slots; ++k) {
            const double s = (k + 0.5) * kKerbSlot;
            bool blocked = false;
            for (std::size_t i = 0; i < n && !blocked; ++i) blocked = std::abs(s - at[i]) < clear[i];
            if (blocked) continue;
            while (j + 2 < n && at[j + 1] <= s) ++j;
            const glm::dvec2 a = road.pts[j], dir = glm::normalize(road.pts[j + 1] - a);
            const glm::dvec2 right(-dir.y, dir.x);
            for (const int side : {1, -1}) {
                const glm::dvec2 p = a + dir * (s - at[j]) + right * (side * (road.width * 0.5 - 1.05));
                if (!(grid::cellAt(p.x, p.y) == cell)) continue;
                Rng r(rng::hash(plan.seed(), kSalt, std::int64_t(ri), k, side));
                if (!r.chance(occupancy(plan.zoneAt(p)))) continue;
                const Model m = pickModel(r, false);
                const glm::dvec2 along = p + dir * double(r.uniform(-0.6f, 0.6f));
                const glm::vec3 paint = pickPaint(r, m);
                // Downtown, a few are taxis waiting at the kerb (their own draw: the rest stay).
                const bool taxi = plan.zoneAt(p) == grid::Zone::Downtown &&
                                  rng::hash(plan.seed(), kSalt, 0x7A11, std::int64_t(ri), k, side) % 100 < 12;
                out.push_back(car(taxi ? Model::Taxi : m, along, dir * double(side),
                                  float(roadHeight(plan.island(), along)), origin, taxi ? kTaxiPaint : paint));
            }
        }
    }
}

// A point of a placement's lot frame (x right, z toward the street) in world xz.
glm::dvec2 lotPoint(const Placement& p, glm::dvec2 origin, float x, float z) {
    const glm::vec2 r(p.forward.y, -p.forward.x);
    return origin + glm::dvec2(p.centre + r * x + p.forward * z);
}

void atBuildings(std::vector<Plant>& out, const town::Plan& plan, grid::CellCoord cell,
                 const std::vector<Placement>& buildings) {
    const glm::dvec2 origin = grid::cellOrigin(cell);
    const auto ground = [&](glm::dvec2 p) { return float(plan.island().ground(p)); };
    for (const Placement& b : buildings) {
        Rng r(rng::hash(plan.seed(), kSalt, cell.x, cell.z, std::int64_t(b.seed)));
        const Footprint& f = b.footprint;
        const Footprint& l = b.lot;
        const glm::dvec2 street(b.forward);
        if (b.type == BuildingType::Victorian && r.chance(0.6f)) {
            // Beside the house, nose level with its front, in the wider side gap.
            const float right = l.max.x - f.max.x, left = f.min.x - l.min.x;
            if (std::max(left, right) < 2.6f) continue;
            const float x = right >= left ? (f.max.x + l.max.x) * 0.5f : (f.min.x + l.min.x) * 0.5f;
            const glm::dvec2 p = lotPoint(b, origin, x, f.max.y - 2.6f);
            const Model m = pickModel(r, false);
            out.push_back(car(m, p, street, ground(p), origin, pickPaint(r, m)));
        } else if (b.type == BuildingType::Villa && r.chance(0.7f)) {
            // On the driveway, nose to the garage (or beside the house without one).
            const std::vector<LocalBox> g = villaBoxes(randomBuilding(b.type, b.seed, l, 0).villa);
            const float x = g.empty() ? f.max.x + 1.6f : (g[0].min.x + g[0].max.x) * 0.5f;
            const float y = g.empty() ? f.max.y - 2.6f : g[0].max.z + 3.0f;
            if (x + 1.2f > l.max.x || y + 2.5f > l.max.y) continue;
            const glm::dvec2 p = lotPoint(b, origin, x, y);
            const Model m = pickModel(r, false);
            out.push_back(car(m, p, -street, ground(p), origin, pickPaint(r, m)));
        } else if (b.type == BuildingType::Warehouse && l.max.y - f.max.y >= 6.0f) {
            // Nose-in spaces along the front, 3 m apart.
            for (float x = f.min.x + 1.5f; x + 1.5f <= f.max.x; x += 3.0f) {
                if (!r.chance(0.45f)) continue;
                const glm::dvec2 p = lotPoint(b, origin, x, f.max.y + 3.0f);
                const Model m = pickModel(r, true);
                out.push_back(car(m, p, -street, ground(p), origin, pickPaint(r, m)));
            }
        } else if (b.type == BuildingType::Barn && r.chance(0.7f)) {
            const glm::dvec2 p = lotPoint(b, origin, f.max.x + 2.5f, f.centre().y);
            out.push_back(car(Model::Suv, p, street, ground(p), origin, pickPaint(r, Model::Suv)));
        }
    }
}

}  // namespace

void dropCarsInTrees(std::vector<Plant>& cars, const std::vector<Plant>& plants) {
    std::erase_if(cars, [&](const Plant& car) {
        const glm::vec3 h = carHalfExtents(car.model);
        const glm::vec2 f(std::sin(car.yaw), std::cos(car.yaw)), r(f.y, -f.x);
        for (const Plant& t : plants) {
            if (int(t.model) >= kFirstBush) continue;
            const glm::vec2 d(t.pos.x - car.pos.x, t.pos.z - car.pos.z);
            const float margin = 0.3f + 0.35f * t.scale;
            if (std::abs(glm::dot(d, f)) < h.z + margin && std::abs(glm::dot(d, r)) < h.x + margin) return true;
        }
        return false;
    });
}

std::vector<Plant> parkCars(const town::Plan& plan, grid::CellCoord cell,
                            const std::vector<Placement>& buildings) {
    std::vector<Plant> out;
    kerbside(out, plan, cell);
    atBuildings(out, plan, cell, buildings);
    return out;
}

}  // namespace gen
