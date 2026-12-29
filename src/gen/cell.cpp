#include "gen/trails.hpp"
#include "gen/showroom.hpp"
#include "gen/patio.hpp"
#include "gen/building_mix.hpp"
#include "gen/front_walk.hpp"
#include "gen/cell.hpp"
#include "gen/ruins.hpp"
#include "gen/blast_facade.hpp"
#include "gen/cottage_sites.hpp"
#include "gen/hillside.hpp"
#include "gen/forecourt.hpp"
#include "gen/foundation.hpp"
#include "gen/distant_building.hpp"
#include "gen/lake_surface.hpp"
#include "gen/plant_parts.hpp"
#include "gen/river_surface.hpp"
#include "gen/harbour.hpp"
#include "gen/parking_lots.hpp"
#include "gen/airfield.hpp"
#include "gen/news.hpp"
#include "gen/facility.hpp"
#include "gen/railway.hpp"
#include "gen/city_ground.hpp"
#include "gen/field_mesh.hpp"
#include "gen/forest.hpp"
#include "gen/road_mesh.hpp"
#include "gen/metro_skyline.hpp"
#include "historic_quarter.hpp"
#include "gen/stone_house.hpp"
#include "parking_sites.hpp"
#include "gen/viaduct.hpp"
#include "gen/rural.hpp"
#include "gen/signs.hpp"
#include "gen/square.hpp"
#include "gen/terrain_mesh.hpp"
#include "gen/yard.hpp"
#include "noise.hpp"
#include "rng.hpp"
#include <algorithm>
#include <cmath>
#include <array>
namespace gen {
namespace {
bool fitPad(const terrain::Island& island, glm::dvec2 origin, Placement& p, float plotFront = 0) {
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
void addRiverStones(std::vector<Vertex>& out, const town::Plan& plan, grid::CellCoord cell) {
    const auto& land = plan.island();
    const auto& water = land.watershed();
    const auto origin = grid::cellOrigin(cell);
    const auto nearby = water.reachesNear(origin + grid::kCellSize * 0.5);
    if (nearby.empty()) return;
    const auto roads = plan.roadsNear(cell, 20.0);
    for (const auto i : nearby) {
        const auto& reach = water.reaches()[i];
        if (reach.kind == terrain::Watercourse::Wetland) continue;
        Rng rng(rng::hash(reach.id, 0x570E));
        const double t = rng.uniform(0.13f, 0.87f);
        const double sign = rng.chance(0.5f) ? -1.0 : 1.0;
        const auto bank = glm::mix(reach.from.position, reach.to.position, t) + sign * water.bankOffset(i, t) * 1.05;
        if (grid::cellAt(bank.x, bank.y) != cell || plan.nearRail(bank, 10.0)) continue;
        const auto height = land.ground(bank);
        const auto hit = water.sample(bank);
        if (!hit || hit->signedBankDistance < 0.0 || height < hit->surface - 0.15 || height > hit->surface + 0.75) continue;
        if (std::any_of(roads.roads.begin(), roads.roads.end(), [&](const auto& road) {
            return !town::footprintClearOfRoad(bank, {1, 0}, glm::dvec2(6.0), *road.road);
        })) continue;
        const auto p = bank - origin;
        const glm::vec3 centre(float(p.x), float(height) - 0.04f, float(p.y));
        const float radius = rng.uniform(0.17f, 0.68f);
        const float tone = rng.uniform(0.62f, 0.93f);
        plant::blob(out, centre, radius * glm::vec3(1.0f, 0.55f, 0.85f), 0, 0.24f, rng, centre,
                    {Material::Rock, tone * glm::vec3(1.0f, 0.94f, 0.86f)});
    }
}
}              
bool lowDowntown(const town::Plan& plan, glm::dvec2 p) {
    const double out = glm::length(p - grid::kTownCentre);
    if (out < kLowFromCentre) return false;
    const double n = noise::fbm(rng::hash(plan.seed(), 0x10DA), p / 260.0, 2);
    return n + 0.25 * glm::smoothstep(kLowFromCentre, kLowFromCentre + 150.0, out) > 0.36;
}
static std::vector<Placement> buildPlacements(const town::Plan& plan, grid::CellCoord cell) {
    const glm::dvec2 origin = grid::cellOrigin(cell);
    std::vector<Placement> out;
    for(const auto& site:plan.stops()) if(grid::cellAt(site.centre.x,site.centre.y)==cell && stopClear(plan,site,cell)) {
        Placement p;
        p.seed=rng::hash(plan.seed(),0xFE12,site.road,site.segment);
        p.fuel=p.services=true; p.joins=site.joins; p.base=site.base; p.footing=site.footing;
        p.centre=glm::vec2(site.centre-origin); p.forward=glm::vec2(site.front);
        p.footprint=p.lot={{-43,-23},{43,23}};
        out.push_back(p);
    }
    const auto plots = plan.plotsAt(cell);
    std::optional<town::RoadView> roads;
    const auto overlapsRoad = [&](const Placement& p) {
        if (plan.showcase() != town::Showcase::None ||
            (p.type != BuildingType::Office && p.type != BuildingType::HighRise && p.type != BuildingType::Loft &&
             !(p.type == BuildingType::Villa && p.lot.size().x >= 84.f))) return false;
        if (!roads) roads.emplace(plan.roadsNear(cell, 112.0));
        const auto mid = glm::dvec2(p.footprint.centre());
        const glm::dvec2 front(p.forward), right(front.y, -front.x);
        const auto centre = origin + glm::dvec2(p.centre) + right * mid.x + front * mid.y;
        return std::any_of(roads->roads.begin(), roads->roads.end(), [&](const town::RoadRef& ref) {
            return !town::footprintClearOfRoad(centre, glm::dvec2(p.forward), glm::dvec2(p.footprint.size()) * .5, *ref.road);
        });
    };
    const auto* dealer=plan.showroomIn(cell);
    for (const auto& ref : plots.plots) {
        const town::Plot& plot = *ref.plot;
        if (dealer && dealer->plot==plot.centre) {
            out.push_back(showroom(*dealer,ref,origin));
            continue;
        }
        Rng r(plot.seed);
        if (plot.site!=town::PublicSite::None || plot.square || plot.news || plot.parking != town::ParkingUse::None) continue;
        if (plot.civic) {                                        
            Placement p;
            p.plot = ref.index;
            p.type = BuildingType::Civic;
            p.seed = r.next();
            p.lot = {-glm::vec2(plot.size * 0.5), glm::vec2(plot.size * 0.5)};
            p.footprint = footprintOf(randomBuilding(p.type, p.seed, p.lot, 0));
            p.centre = glm::vec2(plot.centre - origin);
            p.forward = glm::vec2(plot.front);
            if (fitPad(plan.island(), origin, p)) { planWalk(p, plot, origin); out.push_back(p); }
            continue;
        }
        if (plot.flex) {
            Placement p;
            p.plot = ref.index;
            p.type = BuildingType::Flex;
            p.seed = r.next();
            p.lot = {-glm::vec2(plot.size * 0.5), glm::vec2(plot.size * 0.5)};
            p.footprint = footprintOf(randomBuilding(p.type, p.seed, p.lot, 0));
            p.centre = glm::vec2(plot.centre - origin);
            p.forward = glm::vec2(plot.front);
            if (fitPad(plan.island(), origin, p)) { planWalk(p, plot, origin); out.push_back(p); }
            continue;
        }
        const town::Neighbourhood& nb = *ref.hood;
        const bool city = plot.zone == grid::Zone::Downtown;
        const auto district = ref.index < -1 ? plan.metro().district(plot.centre) : town::District::Rural;
        Mix mix = district == town::District::Downtown             ? kMetroCore
                         : district == town::District::Midtown ||
                           district == town::District::Commercial         ? kMetroMidtown
                         : district == town::District::InnerResidential   ? kMetroHousing
                         : district == town::District::Suburb            ? kMetroSuburb
                         : nb.suburb                                         ? kSuburb
                         : nb.dense && plot.zone == grid::Zone::Residential ? kDense
                         : city && plot.hood != 0 && nb.zone == grid::Zone::Downtown ? kCity
                         : city && plot.hood != 0                          ? kCentre
                         : city && lowDowntown(plan, plot.centre)          ? kLowDowntown
                                                                           : kMixes[std::size_t(plot.zone)];
        const auto use = ref.index < -1 ? plots.tile->use : district;
        mix.weight = plan.cityPlan().buildings(use, plot.zone, mix.weight);
        float density = plan.cityPlan().density(use, plot.zone, mix.build * nb.density / .85f);
        if (plan.showcase() == town::Showcase::None) {
            const float patch = float(noise::fbm(rng::hash(plan.seed(),0xB10C),plot.centre/310.,3));
            const auto* tile = plan.metro().tile(town::layoutAt(plot.centre));
            const auto& towns = plan.towns();
            const auto centre = nb.town > 0 && std::size_t(nb.town) < towns.size()
                                ? towns[std::size_t(nb.town)].centre : grid::kTownCentre;
            const double radius = nb.village ? nb.reach : nb.town > 0 ? 1200. : 2600.;
            const double distance = tile ? glm::distance(plot.centre,plan.metro().metros()[tile->metro].centre) /
                                           plan.metro().metros()[tile->metro].radius :
                                           glm::distance(plot.centre,centre)/radius;
            const float edge = float(glm::smoothstep(.24,1.08,distance));
            density *= std::clamp(1.09f-.30f*edge+patch*(city ? .35f : .76f),.38f,1.32f);
            if (district==town::District::Suburb) {
                mix.weight[std::size_t(BuildingType::Loft)] *=
                    glm::mix(.3f,2.4f,glm::smoothstep(-.05f,.28f,patch))*(1.f-.52f*edge);
                if (nb.density>1.f) density=std::max(density,.88f);
            }
            if (nb.village) density = std::clamp(.99f - .09f * edge + patch * .22f, .76f, 1.f);
            auto& towers = mix.weight[std::size_t(BuildingType::HighRise)];
            towers *= std::clamp(1.35f-edge+patch, .15f,1.9f);
            if (towers > 0.f && tile && ref.index < -1)
                towers *= towerWeight(plan.metro().metros()[tile->metro],use,plot.centre,patch);
            if (plot.zone == grid::Zone::Residential && !nb.dense && mix.weight[std::size_t(BuildingType::Victorian)] > 0)
                mix.weight[std::size_t(BuildingType::Villa)] += std::clamp(.17f+.47f*edge-.7f*patch,0.f,.85f);
        }
        const float envelope = ref.index < -1 && plots.tile->use != town::District::Farmstead &&
            plan.metro().tile(town::layoutAt(plot.centre)) ? plan.metro().builtCoverage(plot.centre) : 1.0f;
        const float row = town::stoneCoverage(nb, plot.centre);
        if (isPark(plot) || !r.chance(std::max(density * envelope, row)) ||
            std::none_of(mix.weight.begin(), mix.weight.end(), [](float w) { return w > 0.0f; })) continue;
        Placement p;
        p.plot = ref.index;
        float sample = r.uniform();
        if (plan.showcase() == town::Showcase::Industry) {
            const auto pair = rng::hash(plan.seed(), 0x97B, ref.index / 2);
            const int half = (ref.index & 1) ^ int(pair & 1);
            sample = 0.25f + 0.5f * float(half);
        }
        p.type = pickType(sample, mix);
        if (plan.showcase()==town::Showcase::None) {
            if (plot.zone==grid::Zone::Residential && plot.size.x>=34. && plot.size.y>=34.)
                p.type=BuildingType::Villa;
            if (city && plot.size.x>=42. && plot.size.y>=36. &&
                mix.weight[std::size_t(BuildingType::HighRise)]>.08f) p.type=BuildingType::HighRise;
        }
        if (p.type == BuildingType::HighRise && (plot.size.x < 16.5 || plot.size.y < 17.5))
            p.type = BuildingType::Office;
        if (nb.oldTown || (nb.avenue && plot.size.x<34.)) p.type=BuildingType::Loft;
        if (nb.avenue && p.type==BuildingType::Loft) p.avenue=true;
        if (nb.mediterranean && p.type==BuildingType::Victorian) p.type=BuildingType::Villa;
        p.seed = r.next();
        p.mediterranean=nb.mediterranean;
        if (row > 0) p.stone = town::stoneStyle(plan.seed(), nb, plot);
        if (p.stone != StoneHouse::None && ref.index < -1)
            p.partyWalls = town::partyWalls(plots.tile->plots, -ref.index-2, isPark);
        const glm::vec2 half(plot.size * 0.5);
        p.lot = nb.oldTown ? Footprint{-half,half} : buildingLot(p.type, {-half, half}, r);
        if (p.type == BuildingType::Office && glm::any(glm::lessThan(p.lot.size(), glm::vec2(9.0f)))) continue;
        if (plot.tight && p.type == BuildingType::Victorian) p.lot.max.y += kTightPull;
        const auto model = p.model();
        p.footprint = footprintOf(model);
        p.centre = glm::vec2(plot.centre - origin);
        p.forward = glm::vec2(plot.front);
        if (p.type == BuildingType::Victorian || p.type == BuildingType::Barn || p.type == BuildingType::Villa) {
            const float a = r.uniform(-0.06f, 0.06f), c = std::cos(a), s = std::sin(a);
            p.forward = {c * p.forward.x - s * p.forward.y, s * p.forward.x + c * p.forward.y};
            p.centre += glm::vec2(p.forward.y, -p.forward.x) * r.uniform(-0.8f, 0.8f);
        }
        if (plan.showcase()==town::Showcase::None && half.x>10.55f && half.x<31.f && half.y>11.45f && !plot.tight &&
            (p.type==BuildingType::Warehouse || p.type==BuildingType::Office) && rng::hash(p.seed,0xF0E1)%5==0) {
            Placement candidate=p;
            candidate.fuel=true;
            candidate.footprint={{-10,half.y-22.4f},{10,half.y-.4f}};
            if (fitPad(plan.island(),origin,candidate,half.y) && candidate.base-candidate.footing<.94f) p=candidate;
        }
        if (overlapsRoad(p) || (!p.fuel && !fitPad(plan.island(), origin, p, half.y))) continue;
        planWalk(p, plot, origin);
        if (p.type == BuildingType::Villa) planDrive(p, model.villa, plot, origin);
        if (p.type == BuildingType::Victorian || p.type == BuildingType::Villa || p.type == BuildingType::Barn)
            planSideDrive(p, glm::dot(glm::vec2(plot.centre-origin)-p.centre,p.walk.right()), half.x);
        if (plan.showcase()==town::Showcase::None) planPatio(p,plan.island(),plot,origin);
        out.push_back(p);
        if (p.patio.present() || p.fuel || plan.showcase() != town::Showcase::None) continue;
        if ((p.type != BuildingType::Victorian && p.type != BuildingType::Villa) || !r.chance(0.6f)) continue;
        Placement shed;
        shed.type = BuildingType::Shed;
        shed.seed = r.next();
        shed.lot = {-half, half};
        shed.footprint = footprintOf(randomBuilding(shed.type, shed.seed, shed.lot, 0));
        shed.centre = glm::vec2(plot.centre - origin);
        shed.forward = glm::vec2(plot.front);
        const glm::vec2 hc = p.centre - shed.centre, hr(p.forward.y, -p.forward.x);
        const glm::vec2 hs = p.footprint.size() * 0.5f + 1.5f, hm = p.footprint.centre();
        const glm::vec2 houseAt(glm::dot(hc + hr * hm.x + p.forward * hm.y, glm::vec2(shed.forward.y, -shed.forward.x)),
                                glm::dot(hc + hr * hm.x + p.forward * hm.y, shed.forward));
        const glm::vec2 d = glm::abs(shed.footprint.centre() - houseAt);
        const glm::vec2 reach = shed.footprint.size() * 0.5f + glm::vec2(std::max(hs.x, hs.y));
        const auto yard = shed.footprint.centre();
        const auto at = shed.centre-p.centre+p.walk.right()*yard.x+p.walk.front*yard.y;
        if (p.drive.covers(at,.5f*glm::length(shed.footprint.size())+.3f)) continue;
        if ((d.x > reach.x || d.y > reach.y) && fitPad(plan.island(), origin, shed)) out.push_back(shed);
    }
    for (const Farmstead& f : farmsteadsIn(plan, cell)) {
        Rng r(f.seed);
        for (const BuildingType type : {BuildingType::Barn, BuildingType::Victorian}) {
            Placement p;
            p.type = type;
            p.seed = r.next();
            const glm::vec2 half = type == BuildingType::Barn ? glm::vec2(12.0f, 15.0f) : glm::vec2(10.0f, 11.0f);
            p.lot = {-half, half};
            p.footprint = footprintOf(randomBuilding(p.type, p.seed, p.lot, 0));
            const double offset = type == BuildingType::Barn ? -16.0 : 14.0;
            p.centre = glm::vec2(f.site + f.side * offset - origin);
            p.forward = glm::vec2(f.front);
            if (fitPad(plan.island(), origin, p)) {
                planFarmWalk(p);
                // Face the shared farm lane between the barn and house.
                const float inward = glm::dot(glm::vec2(f.side),p.walk.right()) * (offset < 0 ? 1.f : -1.f);
                planSideDrive(p, inward*2.f, half.x);
                out.push_back(p);
            }
        }
    }
    baseBarracks(plan,cell,out);
    if (const auto* studio = plan.studioAt(cell))
        out.push_back(newsroom(plan,*studio,cell));
    for (const auto& site : plan.outposts()) {
        if (grid::cellAt(site.centre.x,site.centre.y) != cell) continue;
        auto p = barracks(site.centre-origin,site.front,site.seed);
        if (!fitPad(plan.island(),origin,p,float(site.setback))) continue;
        p.walk.start = {0,p.entry.start.z + .3f*p.entry.count};
        p.walk.gate = {0,float(site.setback)};
        p.walk.width = p.walk.mouth = 1.28f;
        out.push_back(p);
    }
    islandCottages(plan.island(),cell,fitPad,out);
    if (lakeBorderCell(plan,cell))
        if (auto house = lakeCottage(plan,cell,plots,fitPad)) out.push_back(*house);
    return out;
}
std::vector<Placement> planCell(const town::Plan& plan, grid::CellCoord cell) {
    constexpr int side = town::kCellsPerLayoutSide;
    const auto tile = plan.layout({grid::floorDiv(cell.x, side), grid::floorDiv(cell.z, side)});
    if (!tile) return buildPlacements(plan, cell);
    auto& entry = tile->buildings->cells[std::size_t(grid::floorMod(cell.z, side) * side + grid::floorMod(cell.x, side))];
    std::call_once(entry.ready, [&] { entry.buildings = buildPlacements(plan, cell); });
    return entry.buildings;
}
std::vector<Vertex> generateCell(const town::Plan& plan, grid::CellCoord cell, int lod, const fire::Cell* damage) {
    std::vector<Vertex> v;
    const CityGround city(plan, cell);
    TerrainSurface surface(v, terrainQuads(lod), grid::kCellSize);
    addCellTerrain(v, plan, cell, lod, &city, surface, damage);
    tintGroundCover(v, plan, cell);
    if (plan.showcase() == town::Showcase::None) markFieldBackdrop(v, plan, cell);
    addLakeSurface(v, plan, grid::cellOrigin(cell), grid::kCellSize);
    addRiverSurface(v, plan.island().watershed(), grid::cellOrigin(cell), grid::kCellSize, lod <= 1);
    if (lod <= 1) addRiverStones(v, plan, cell);
    if (lod <= 1) addPondStones(v, plan.island(), cell);
    if (plan.showcase() == town::Showcase::None) addFields(v, plan, cell, lod, surface);
    addFrontWalks(v, plan, cell, lod, surface);
    addTrails(v, plan, cell, lod, surface);
    addTracks(v, plan, cell, lod, surface);
    addRoadBed(v, plan, cell, surface, city.roads());
    addRoads(v, plan, cell, lod);
    addViaducts(v, plan, cell, lod);
    addMonument(v, plan, cell, lod);
    addSquares(v, plan, cell, lod);
    addAirfields(v, plan, cell, lod, &surface);
    addHarbours(v, plan, cell, lod);
    addParkingLots(v, plan, cell, lod);
    addRailway(v, plan, cell, lod);
    MeshBuilder m(v);
    addRuralFences(m, plan, cell, lod, nullptr, damage);
    if (plan.showcase() == town::Showcase::None) addCellFences(m, plan, cell, lod, nullptr, damage);
    addSigns(m, plan, cell, lod);
    addCellBuildings(v, plan, cell, lod, false, false, &surface, damage);
    return v;
}
void addCellBuildings(std::vector<Vertex>& v, const town::Plan& plan, grid::CellCoord cell, int lod,
                      bool simplified, bool skylineOnly, const TerrainSurface* surface, const fire::Cell* damage) {
    MeshBuilder m(v);
    auto placements = planCell(plan, cell);
    const std::size_t towers = std::count_if(placements.begin(), placements.end(),
        [](const Placement& p) { return p.type == BuildingType::HighRise; });
    const std::size_t limit = std::max<std::size_t>(skylineOnly ? 5 : 16, towers);
    if (simplified && placements.size() > limit) {
        const auto rank = [](const Placement& p) {
            const int priority = p.type == BuildingType::HighRise ? 0 : p.type == BuildingType::Warehouse ? 1 : 2;
            return std::pair(priority, rng::hash(p.seed, 0xD1574));
        };
        std::partial_sort(placements.begin(), placements.begin() + std::ptrdiff_t(limit), placements.end(),
                          [&](const Placement& a, const Placement& b) { return rank(a) < rank(b); });
        placements.resize(limit);
    }
    for (const Placement& p : placements) {
        const std::size_t first = v.size();
        const auto* burn=damage ? damage->find(p.seed) : nullptr;
        const bool ruin=burn && burn->ruined();
        if (ruin) drawRuin(m,p,*burn,lod);
        else if (p.dealership()) { drawShowroom(m,p,lod,damage); showroomRamp(m,p); }
        else if (p.fuel) drawForecourt(m, p, lod);
        else {
            auto building = p.model();
            if (simplified) addDistantBuilding(m, p, building);
            else {
                if (plan.showcase() == town::Showcase::Industry) {
                    if (p.type == BuildingType::Warehouse)
                        building.warehouse.cladding = {Material::Brick, {0.72f, 0.47f, 0.38f}};
                    if (p.type == BuildingType::Loft) building.office.shops = true;
                }
                generateBuilding(m, building, lod);
            }
            foundation(m, p, building, lod, simplified, foundationBottom(p,surface)-p.base);
        }
        if (burn && !ruin) { burnFacade(v,first,*burn); blastFacade(m,first,p,*burn,simplified ? 2 : lod,&plan.island(),grid::cellOrigin(cell)); }
        const std::size_t end = v.size();
        if (!ruin && lod < 2 && !simplified) { drawApproach(m,p); stone::stoop(m,p); }
        if (!ruin && p.patio.present() && !simplified) drawPatio(m,p,lod);
        if (!ruin && lod<2 && p.gatehouse() && !simplified) drawGatehouse(m,gatehouseBase(plan,cell,p),lod);
        for (std::size_t i = first; i < end; ++i) v[i].pos.y += p.base;
        placeBuilding(v,first,p);
    }
}
}
