#include "junction.hpp"
#include "gen/street_identity.hpp"
#include "gen/parking.hpp"
#include "gen/esplanade.hpp"
#include "gen/parking_pose.hpp"
#include "gen/driveway_surface.hpp"
#include "gen/terrain_mesh.hpp"
#include "gen/road_stop.hpp"
#include "gen/works.hpp"

#include "gen/car.hpp"
#include "gen/carport.hpp"
#include "gen/airport_carts.hpp"
#include "gen/formula_stand.hpp"
#include "gen/wheel_loader.hpp"
#include "gen/showroom.hpp"
#include "gen/parking_lots.hpp"
#include "parking_sites.hpp"
#include "gen/road_parts.hpp"
#include "rng.hpp"

#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <unordered_set>

namespace gen {

Model pickModel(Rng& r, bool work, float supercarShare) {
    float u = r.uniform();
    if (work) return u < .29f ? Model::Van : u < .53f ? Model::BoxVan : u < .77f ? Model::Pickup :
                     u < .9f ? Model::Suv : Model::Estate;
    if (u < supercarShare) return Model::Saetta;
    u = (u - supercarShare) / (1.f - supercarShare); // Keep the relative mix of the other cars.
    return u < .24f ? Model::Sedan : u < .315f ? Model::Hatchback : u < .39f ? Model::HatchUpright :
           u < .465f ? Model::Coupe : u < .54f ? Model::CoupeShort :
           u < .67f ? Model::Estate : u < .82f ? Model::Suv : u < .89f ? Model::Executive :
           u < .94f ? Model::Pickup : u < .98f ? Model::Van : Model::BoxVan;
}

Model pickTrafficModel(Rng& r, bool coast) {
    if (r.chance(.20f)) return pickModel(r, true);
    if (r.chance(.15f)) return r.chance(.57f) ? Model::CafeBike : Model::CruiserBike;
    return pickModel(r, false, coast ? kCoastalV8Share : 0.f);
}

glm::vec3 pickPaint(Rng& r, Model m) {
    static constexpr glm::vec3 kVivid[] = {                    
        {0.6f, 0.05f, 0.03f}, {0.02f, 0.22f, 0.6f}, {0.75f, 0.42f, 0.02f}, {0.05f, 0.4f, 0.12f},
        {0.42f, 0.05f, 0.35f}, {0.02f, 0.42f, 0.45f}};
    if (isSaetta(m) || isBike(m)) {
        constexpr glm::vec3 lacquer[] = {kScarlet,{.93f,.52f,.018f},{.027f,.18f,.31f},
                                       {.055f,.064f,.078f},{.89f,.85f,.81f},kCrimson};
        return r.pick(lacquer);
    }
    if (m == Model::BoxVan) return r.pick(kVivid);
    static constexpr glm::vec3 kPaints[] = {
        {0.85f, 0.85f, 0.83f}, {0.85f, 0.85f, 0.83f}, {0.02f, 0.02f, 0.02f}, {0.02f, 0.02f, 0.025f},
        {0.5f, 0.52f, 0.55f},  {0.5f, 0.52f, 0.55f},  {0.2f, 0.21f, 0.22f},  {0.45f, 0.03f, 0.03f},
        {0.04f, 0.1f, 0.32f},  {0.05f, 0.16f, 0.09f}, {0.5f, 0.44f, 0.33f},  {0.1f, 0.3f, 0.55f}};
    return r.pick(kPaints) * r.uniform(0.92f, 1.05f);
}

namespace {

constexpr std::uint64_t kSalt = 0xCA55;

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

                                                                                
town::JunctionSet junctions(const std::vector<town::RoadRef>& roads) {
    town::JunctionMap<int> seen;
    for (const auto& ref : roads) {
        const auto& road = *ref.road;
        town::JunctionSet mine;
        for (const glm::dvec2& p : road.pts) mine.insert(town::JunctionKey(p));
        for (const auto k : mine) ++seen[k];
    }
    town::JunctionSet out;
    for (const auto& [k, n] : seen)
        if (n > 1) out.insert(k);
    return out;
}

void kerbside(std::vector<Plant>& out, const town::Plan& plan, grid::CellCoord cell,
              const std::vector<Placement>& buildings) {
    const glm::dvec2 origin = grid::cellOrigin(cell);
    const auto view = plan.roadsNear(cell, 38.0);
    roadparts::StreetSurface surface(plan.roads(), origin);
    for (const auto& ref : view.roads) surface.add(*ref.road);
    town::JunctionSet shared;
    bool sharedBuilt = false;
    for (const auto& ref : view.roads) {
        const auto& road = *ref.road;
        if (road.kind != town::RoadKind::Street && road.kind != town::RoadKind::Collector) continue;
        if (road.sidewalk <= 0.0 || road.width < town::kParkingWidth || road.pts.size() < 2) continue;
        if (town::esplanade::divided(road)) {
            avenue::park(out,plan,cell,road,surface);
            continue;
        }
        const auto ri=streetIdentity(ref,plan.frame().streaming);
        if (!sharedBuilt) shared = junctions(view.roads), sharedBuilt = true;

                                                                                      
                                                                                            
        const std::size_t n = road.pts.size();
        std::vector<double> at(n, 0.0), clear(n, 0.0);
        for (std::size_t i = 1; i < n; ++i) at[i] = at[i - 1] + glm::length(road.pts[i] - road.pts[i - 1]);
        for (std::size_t i = 0; i < n; ++i) {
            if (i == 0 || i + 1 == n || shared.contains(town::JunctionKey(road.pts[i]))) {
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
                const auto forward = dir*double(side);
                const auto model = taxi ? Model::Taxi : m;
                out.push_back(car(model,along,forward,0.f,origin,taxi ? kTaxiPaint : paint));
                seatParkedCar(out.back(),[&](double x,double z) {
                    const double at = s + glm::dot(along-p,dir) + z*side;
                    if (road.grade) return lift + road.gradeAt(at);
                    const auto q = along + forward*z + glm::dvec2(forward.y,-forward.x)*x;
                    return surface.height(q,roadHeight(plan.island(),q),lift,0.);
                });
            }
        }
    }
}

                                                                                 
void atBuildings(std::vector<Plant>& out, const town::Plan& plan, grid::CellCoord cell,
                 const std::vector<Placement>& buildings) {
    const glm::dvec2 origin = grid::cellOrigin(cell);
    TerrainProbe ground(plan.island());
    for (const Placement& b : buildings) {
        Rng r(rng::hash(plan.seed(), kSalt, cell.x, cell.z, std::int64_t(b.seed)));
        const auto park=[&](Model model,glm::dvec2 p,glm::dvec2 dir) {
            out.push_back(car(model,p,dir,0.f,origin,pickPaint(r,model)));
            seatParkedCar(out.back(),[&](double x,double z) {
                const auto q = p + dir*z + glm::dvec2(dir.y,-dir.x)*x;
                const float along = glm::dot(glm::vec2(q-origin-glm::dvec2(b.centre)),b.drive.front);
                return walkHeight(b.drive,plan.island(),q,along,ground.height(q),driveSlab(b),0);
            });
        };
        if (b.carport!=Carport::None) {
            if (policeFacility(b.facility) || !r.chance(.41f)) continue;
            const carport::Lane lane(b);
            const auto local=lane.at(0,lane.parkingFloor(),lane.parkingCentre());
            const auto pos=origin+glm::dvec2(local.x,local.z);
            const auto model=r.chance(.45f) ? Model::Hatchback : Model::Sedan;
            out.push_back(car(model,pos,glm::dvec2(lane.front),local.y,origin,pickPaint(r,model)));
        } else if (b.dealership()) displayVehicles(out,b);
        else if (b.type == BuildingType::Victorian || b.type == BuildingType::Villa || b.type == BuildingType::Barn) {
            const auto& d = b.drive;
            if (d.width <= 0 || !r.chance(b.type == BuildingType::Victorian ? .6f : .7f)) continue;
            const auto model = b.type == BuildingType::Barn ? Model::Suv : pickModel(r,false,estateDrive(b) ? kEstateV8Share : 0.f);
            const auto half = carHalfExtents(model);
            const float length = d.gate.y - d.start.y;
            const float depth = half.z + (b.garage ? .64f : .30f);
            if (depth + half.z > length-.85f) continue;
            const auto at = d.at(depth/length);
            const float x = glm::dot(at,d.right());
            if (std::abs(x-d.gate.x)+half.x+.16f > d.mouth ||
                std::abs(x-d.start.x)+half.x+.16f > d.width) continue;
            const auto p = origin + glm::dvec2(b.centre+at);
            const glm::dvec2 dir(b.type == BuildingType::Villa ? -d.front : d.front);
            park(model,p,dir);
        } else if(b.services) {
            stopBays([&](float x,float z) {
                if(!r.chance(.42f)) return;
                const auto model=pickModel(r,false);
                const glm::dvec2 f(b.forward),side(f.y,-f.x);
                const auto at=origin+glm::dvec2(b.centre)+f*double(z)+side*double(x);
                out.push_back(car(model,at,z==8.f?-f:f,b.base,origin,pickPaint(r,model)));
            });
        } else if (b.worksParking()) {
            worksBays(b,[&](float x,float z,float,bool) {
                if (!r.chance(.62f)) return;
                const auto at=origin+glm::dvec2(b.centre+b.drive.right()*x+b.forward*z);
                const auto model=pickModel(r,r.chance(.43f));
                park(model,at,-glm::dvec2(b.forward));
            });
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
    if (const auto* q=plan.island().quarryNear(cell)) loader::park(clear,*q,cell);
    for (const auto& field:plan.airfields()) {
        cart::park(clear,field,cell);
        formula::park(clear,field,cell,plan.seed());
    }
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
