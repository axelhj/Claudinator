#include "gen/parking.hpp"

#include "gen/car.hpp"
#include "gen/parking_lots.hpp"
#include "parking_sites.hpp"
#include "gen/road_parts.hpp"
#include "rng.hpp"

#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <unordered_set>

namespace gen {

Model pickModel(Rng& r, bool work) {
    const float u = r.uniform();
    if (work) return u < .29f ? Model::Van : u < .53f ? Model::BoxVan : u < .77f ? Model::Pickup :
                     u < .9f ? Model::Suv : Model::Estate;
    return u < .24f ? Model::Sedan : u < .39f ? Model::Hatchback : u < .54f ? Model::Coupe :
           u < .67f ? Model::Estate : u < .82f ? Model::Suv : u < .89f ? Model::Executive :
           u < .94f ? Model::Pickup : u < .98f ? Model::Van : Model::BoxVan;
}

glm::vec3 pickPaint(Rng& r, Model m) {
    static constexpr glm::vec3 kVivid[] = {                    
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

                                                                          
Plant car(Model m, glm::dvec2 p, glm::dvec2 dir, float y, glm::dvec2 origin, glm::vec3 paint) {
    return {m, {float(p.x - origin.x), y, float(p.y - origin.y)}, float(std::atan2(dir.x, dir.y)),
            1.0f, paint};
}

                                                                                
std::unordered_set<std::uint64_t> junctions(const std::vector<town::RoadRef>& roads) {
    std::unordered_map<std::uint64_t, int> seen;
    for (const auto& ref : roads) {
        const auto& road = *ref.road;
        std::unordered_set<std::uint64_t> mine;
        for (const glm::dvec2& p : road.pts) mine.insert(pointKey(p));
        for (const std::uint64_t k : mine) ++seen[k];
    }
    std::unordered_set<std::uint64_t> out;
    for (const auto& [k, n] : seen)
        if (n > 1) out.insert(k);
    return out;
}

void kerbside(std::vector<Plant>& out, const town::Plan& plan, grid::CellCoord cell,
              const std::vector<Placement>& buildings) {
    const glm::dvec2 origin = grid::cellOrigin(cell);
    const auto view = plan.roadsNear(cell, 38.0);
    std::unordered_set<std::uint64_t> shared;
    bool sharedBuilt = false;
    for (const auto& ref : view.roads) {
        const auto& road = *ref.road;
        const auto ri = ref.seedId;
        if (road.kind != town::RoadKind::Street && road.kind != town::RoadKind::Collector) continue;
        if (road.width > 12.0) continue;
        if (road.sidewalk <= 0.0 || road.width < town::kParkingWidth || road.pts.size() < 2) continue;
        if (!sharedBuilt) shared = junctions(view.roads), sharedBuilt = true;

                                                                                      
                                                                                            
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
                const auto sameFrontage = [&](const Placement& b) {
                    const auto d = origin + glm::dvec2(b.centre) - p;
                    const double across = glm::dot(d, right) * side;
                    return across > -8.0 && glm::length(d) < 85.0;
                };
                if (std::none_of(buildings.begin(), buildings.end(), sameFrontage)) continue;
                bool overlaps = false;
                for (const auto& other : view.roads) {
                    if (other.road == &road) continue;
                    for (std::size_t n = 1; n < other.road->pts.size() && !overlaps; ++n)
                        overlaps = town::segmentDistance(p, other.road->pts[n - 1], other.road->pts[n]) <
                                   other.road->width * 0.5 + 2.3;
                    if (overlaps) break;
                }
                if (overlaps) continue;
                Rng r(rng::hash(plan.seed(), kSalt, std::int64_t(ri), k, side));
                if (!r.chance(occupancy(plan.zoneAt(p)))) continue;
                const Model m = pickModel(r, false);
                const glm::dvec2 along = p + dir * double(r.uniform(-0.6f, 0.6f));
                const glm::vec3 paint = pickPaint(r, m);
                                                                                                 
                const bool taxi = plan.zoneAt(p) == grid::Zone::Downtown &&
                                  rng::hash(plan.seed(), kSalt, 0x7A11, std::int64_t(ri), k, side) % 100 < 12;
                const double lift = roadparts::liftOf(road.kind) + town::kLayerLift * road.layer;
                const auto height = [&](double step) {
                    const double at = s + glm::dot(along - p, dir) + step;
                    return lift + (road.grade ? road.gradeAt(at) : roadHeight(plan.island(), along + dir * step));
                };
                const auto model = taxi ? Model::Taxi : m;
                const double axle = carSpec(model).wheelbase * 0.5;
                const double front = height(double(side) * axle), rear = height(-double(side) * axle);
                out.push_back(car(model, along, dir * double(side), float((front + rear) * 0.5),
                                  origin, taxi ? kTaxiPaint : paint));
                out.back().pitch = float(-std::atan2(front - rear, 2.0 * axle));
            }
        }
    }
}

                                                                                 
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
                                                                                  
            const float right = l.max.x - f.max.x, left = f.min.x - l.min.x;
            if (std::max(left, right) < 2.6f) continue;
            const float x = right >= left ? (f.max.x + l.max.x) * 0.5f : (f.min.x + l.min.x) * 0.5f;
            const glm::dvec2 p = lotPoint(b, origin, x, f.max.y - 2.6f);
            const Model m = pickModel(r, false);
            out.push_back(car(m, p, street, ground(p), origin, pickPaint(r, m)));
        } else if (b.type == BuildingType::Villa && r.chance(0.7f)) {
                                                                                     
            const std::vector<LocalBox> g = villaBoxes(randomBuilding(b.type, b.seed, l, 0).villa);
            const float x = g.empty() ? f.max.x + 1.6f : (g[0].min.x + g[0].max.x) * 0.5f;
            const float y = g.empty() ? f.max.y - 2.6f : g[0].max.z + 3.0f;
            if (x + 1.2f > l.max.x || y + 2.5f > l.max.y) continue;
            const glm::dvec2 p = lotPoint(b, origin, x, y);
            const Model m = pickModel(r, false);
            out.push_back(car(m, p, -street, ground(p), origin, pickPaint(r, m)));
        } else if (b.type == BuildingType::Warehouse && l.max.y - f.max.y >= 6.0f) {
                                                         
            for (float x = f.min.x + 1.5f; x + 1.5f <= f.max.x; x += 3.0f) {
                if (!r.chance(0.45f) || std::abs(x)<4.f) continue;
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

}              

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
    lotCars(out, plan, cell);
    atBuildings(out, plan, cell, buildings);
    if (!out.empty()) {
        const auto roads = plan.roadsNear(cell, 38.0);
        std::erase_if(out, [&](const Plant& car) {
            const auto centre = grid::cellOrigin(cell) + glm::dvec2(car.pos.x, car.pos.z);
            const glm::dvec2 front(std::sin(car.yaw), std::cos(car.yaw));
            const auto half = carHalfExtents(car.model);
            for (const auto& road : roads.roads)
                if (!town::footprintClearOfRoad(centre, front, {half.x, half.z}, *road.road)) return true;
            return false;
        });
    }
    kerbside(out, plan, cell, buildings);
    std::vector<Plant> clear;
    clear.reserve(out.size());
    for (const auto& candidate : out) {
        const glm::vec2 p(candidate.pos.x, candidate.pos.z);
        const bool overlap = std::any_of(clear.begin(), clear.end(), [&](const Plant& other) {
            return glm::length(p - glm::vec2(other.pos.x, other.pos.z)) <= 2.5f &&
                   std::abs(candidate.pos.y - other.pos.y) < 1.8f;
        });
        if (!overlap) clear.push_back(candidate);
    }
    return clear;
}

}                  
