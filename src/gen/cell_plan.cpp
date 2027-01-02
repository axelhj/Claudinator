#include "gen/apartment_blocks.hpp"
#include "gen/building_area.hpp"
#include "gen/building_mix.hpp"
#include "gen/cell.hpp"
#include "gen/backlane.hpp"
#include "gen/city_ground.hpp"
#include "gen/cottage_sites.hpp"
#include "gen/facility.hpp"
#include "gen/forecourt.hpp"
#include "gen/front_walk.hpp"
#include "gen/hillside.hpp"
#include "gen/mews_plan.hpp"
#include "gen/news.hpp"
#include "gen/parcel_sites.hpp"
#include "gen/patio.hpp"
#include "gen/police_station.hpp"
#include "gen/port_access.hpp"
#include "gen/port_houses.hpp"
#include "gen/rural.hpp"
#include "gen/row_sites.hpp"
#include "gen/showroom.hpp"
#include "gen/stone_house.hpp"
#include "historic_quarter.hpp"
#include "country_market.hpp"
#include "parking_sites.hpp"
#include "noise.hpp"
#include "rng.hpp"
#include <algorithm>
#include <cmath>

namespace gen {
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
        p.seed=stationSeed(plan,site);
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
             p.type!=BuildingType::RowHouse && !(p.type == BuildingType::Villa && (p.desert || p.lot.size().x >= 84.f)))) return false;
        if (!roads) roads.emplace(plan.roadsNear(cell, 112.0));
        const auto mid = glm::dvec2(p.grounds().centre());
        const glm::dvec2 front(p.forward), right(front.y, -front.x);
        const auto centre = origin + glm::dvec2(p.centre) + right * mid.x + front * mid.y;
        return std::any_of(roads->roads.begin(), roads->roads.end(), [&](const town::RoadRef& ref) {
            return !town::footprintClearOfRoad(centre, glm::dvec2(p.forward), glm::dvec2(p.grounds().size()) * .5, *ref.road);
        });
    };
    const auto* dealer=plan.showroomIn(cell);
    const auto stations=town::precinctsIn(plan,cell,plots.tile.get());
    for (const auto& ref : plots.plots) {
        const town::Plot& plot = *ref.plot;
        if (dealer && dealer->plot==plot.centre) {
            out.push_back(showroom(*dealer,ref,origin));
            continue;
        }
        const auto site=std::find_if(stations.begin(),stations.end(),[&](const auto& s){return s.centre==plot.centre;});
        if (site!=stations.end()) {
            out.push_back(station::reserve(plan,*site,ref,origin));
            continue;
        }
        Rng r(plot.seed);
        if (plot.site!=town::PublicSite::None || plot.square || plot.news || plot.parking != town::ParkingUse::None) continue;
        if (ref.index< -1 && town::marketVillage(*plots.tile)) {
            Placement p;
            p.plot=ref.index;
            p.type=BuildingType::Villa;
            p.cottage=true;
            p.seed=r.next();
            p.lot={-glm::vec2(plot.size*.5),glm::vec2(plot.size*.5)};
            p.centre=glm::vec2(plot.centre-origin);
            p.forward=glm::vec2(plot.front);
            p.footprint=footprintOf(p.model());
            if (fitPad(plan.island(),origin,p)) {
                planWalk(p,plot,origin);
                out.push_back(p);
            }
            continue;
        }
        if (auto stop=marketStation(plan,ref,origin); stop && !overlapsRoad(*stop)) {
            planWalk(*stop,plot,origin); out.push_back(*stop); continue;
        }
        if (plot.outline.angular()) {
            parcel::place(out,plan,ref,origin,overlapsRoad);
            continue;
        }
        if (!plot.compact && plan.frame().desert() && desertResidence(plan, ref)) {
            if (isPark(plot) || plot.size.x<7.8 || plot.size.y<8.) continue;
            Placement p;
            p.plot=ref.index;
            p.type=BuildingType::Villa;
            p.desert=true;
            p.seed=r.next();
            p.lot={-glm::vec2(plot.size*.5),glm::vec2(plot.size*.5)};
            p.centre=glm::vec2(plot.centre-origin);
            p.forward=glm::vec2(plot.front);
            p.footprint=footprintOf(p.model());
            if (!overlapsRoad(p) && fitPad(plan.island(),origin,p)) {
                planWalk(p,plot,origin);
                out.push_back(p);
            }
            continue;
        }
        if (plot.civic) {
            Placement p;
            p.plot = ref.index;
            p.type = BuildingType::Civic;
            p.seed = r.next();
            p.lot = {-glm::vec2(plot.size * 0.5), glm::vec2(plot.size * 0.5)};
            p.centre = glm::vec2(plot.centre - origin);
            p.forward = glm::vec2(plot.front);
            // The portico fills the standard approach. On a downhill
            // street set the hall further back so the entrance stair can
            // use the actual lot depth without spilling onto the pavement.
            const float edge=p.lot.max.y;
            for (float retreat:{0.f,2.4f,4.8f,6.f}) {
                if (retreat>0 && (!plan.frame().streaming || edge*2-retreat<19.f)) break;
                p.lot.max.y=edge-retreat;
                if (retreat>=4.8f) {
                    p.lot.max.x=.36f*float(plot.size.x);
                    p.lot.min.x=-p.lot.max.x;
                }
                p.footprint=footprintOf(randomBuilding(p.type,p.seed,p.lot,0));
                if (!fitPad(plan.island(),origin,p,edge)) continue;
                planWalk(p,plot,origin);
                out.push_back(p);
                break;
            }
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
        const bool local=plan.frame().streaming || plot.hood!=0;
        const auto district = ref.index < -1 ? plan.metro().district(plot.centre) : town::District::Rural;
        Mix mix = plan.frame().jungle() && plot.zone==grid::Zone::Residential ? kMarketTown
                         : district == town::District::Downtown            ? kMetroCore
                         : district == town::District::Midtown || district == town::District::Commercial ? kMetroMidtown
                         : district == town::District::InnerResidential   ? kMetroHousing
                         : district == town::District::Suburb            ? kMetroSuburb
                         : nb.suburb                                         ? kSuburb
                         : nb.dense && plot.zone == grid::Zone::Residential ? kDense
                         : city && local && nb.zone == grid::Zone::Downtown ? kCity
                         : city && local                                   ? kCentre
                         : city && lowDowntown(plan, plot.centre)          ? kLowDowntown
                                                                           : kMixes[std::size_t(plot.zone)];
        const auto use = ref.index < -1 ? plots.tile->use : district;
        mix.weight = plan.cityPlan().buildings(use, plot.zone, mix.weight);
        float density = plan.cityPlan().density(use, plot.zone, mix.build * nb.density / .85f);
        if (plan.showcase() == town::Showcase::None) {
            const float patch = float(noise::fbm(rng::hash(plan.seed(),0xB10C),plot.centre/310.,3));
            const auto* tile = plan.metro().tile(town::layoutAt(plot.centre));
            const auto& towns = plan.towns();
            const bool named=nb.town>0 || (plan.frame().streaming && nb.town==0);
            const auto centre=named && std::size_t(nb.town)<towns.size() ? towns[nb.town].centre : grid::kTownCentre;
            const double radius=nb.village ? nb.reach : named ? 1200. : 2600.;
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
        if (plan.island().planetary()) density=streetOccupancy(density,plot,nb);
        if (plot.compact && density>0.f) density=std::max(.97f,density);
        const float envelope = ref.index < -1 && plots.tile->use != town::District::Farmstead &&
            plan.metro().tile(town::layoutAt(plot.centre)) ? plan.metro().builtCoverage(plot.centre) : 1.0f;
        const float row = town::stoneCoverage(nb, plot.centre);
        if (isPark(plot) || !r.chance(std::max(density * envelope, row)) ||
            std::none_of(mix.weight.begin(), mix.weight.end(), [](float w) { return w > 0.0f; })) continue;
        Placement p;
        p.plot = ref.index;
        if (plot.compact && plot.zone==grid::Zone::Residential) {
            // These lots already represent individual terrace addresses.
            // Each home has its own entrance, foundation, interior and roof.
            p.seed=r.next();
            p.type=BuildingType::RowHouse;
            p.rowHouse=r.chance(.35f) ? RowHouse::Rented : RowHouse::Owned;
            p.row=row::details(p.seed);
            p.forward=glm::vec2(plot.front);
            p.centre=glm::vec2(plot.centre-origin);
            const float edge=float(plot.size.y*.5);
            const float door=edge-r.uniform(2.42f,3.54f);
            const float depth=std::min(r.uniform(10.24f,14.f),door+edge-1.12f);
            const float half=std::min(4.62f,float(plot.size.x*.5)-.24f);
            p.lot=p.footprint={{-half,door-depth},{half,door}};
            if (!overlapsRoad(p) && fitPad(plan.island(),origin,p,edge)) {
                planWalk(p,plot,origin);
                out.push_back(p);
            }
            continue;
        }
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
        setFrontage(p,plan,plots,ref,r);
        const glm::vec2 half(plot.size * 0.5);
        if (p.type == BuildingType::Office && glm::any(glm::lessThan(p.lot.size(), glm::vec2(9.0f)))) continue;
        if (plot.tight && p.type == BuildingType::Victorian) p.lot.max.y += kTightPull;
        const auto model = p.model();
        p.footprint = footprintOf(model);
        // Where a deep setback would leave a tiny loft on an existing
        // short block, use a shallow shop-house on the same plot.
        if (p.type==BuildingType::Loft && !meetsMinimumFootprint(p)) {
            p.lot={-half,half};
            p.stone=StoneHouse::None;
            p.partyWalls=0;
            if (!p.rowFloors) p.rowFloors=std::uint8_t(model.office.facade.floors);
            p.footprint=footprintOf(p.model());
        }
        p.centre = glm::vec2(plot.centre - origin);
        p.forward = glm::vec2(plot.front);
        if (p.type == BuildingType::Victorian || p.type == BuildingType::Barn || p.type == BuildingType::Villa) {
            if (!positionHouse(p,half,r)) continue;
        }
        if (plan.showcase()==town::Showcase::None && half.x>10.55f && half.x<31.f && half.y>11.45f && !plot.tight && !workplace(nb) &&
            (p.type==BuildingType::Warehouse || p.type==BuildingType::Office) && rng::hash(p.seed,0xF0E1)%5==0) {
            fitForecourt(p,plan,origin,half.y);
        }
        if (!p.fuel && !(p.type==BuildingType::HighRise && model.highRise.floors>=16) &&
            apartments::build(out,plan,ref,origin,[&](Placement& b){
            return !overlapsRoad(b) && fitPad(plan.island(),origin,b,half.y); })) continue;
        if (!p.fuel && row::build(out,plan,ref,origin,overlapsRoad)) continue;
        if (plan.showcase()==town::Showcase::None && !nb.oldTown) carport::reserve(p,plot);
        if (overlapsRoad(p) || (!p.fuel && !fitPad(plan.island(), origin, p, half.y))) continue;
        planWalk(p, plot, origin);
        carport::fit(p,plan.island(),origin);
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
            if (plan.frame().desert()) {
                p.type=BuildingType::Villa;
                p.desert=true;
            }
            p.footprint = footprintOf(p.model());
            const double offset = type == BuildingType::Barn ? -16.0 : 14.0;
            p.centre = glm::vec2(f.site + f.side * offset - origin);
            p.forward = glm::vec2(f.front);
            if (fitPad(plan.island(), origin, p)) {
                planFarmWalk(p);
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
    riverCottages(plan,cell,plots,fitPad,out);
    portHouses(plan,cell,out);
    if (lakeBorderCell(plan,cell))
        if (auto house = lakeCottage(plan,cell,plots,fitPad)) out.push_back(*house);
    if (plots.tile) mews::assign(out,plan,cell,*plots.tile,roads);
    return out;
}
static auto sourceTile(const town::Plan& plan,grid::CellCoord cell) {
    constexpr int n=town::kCellsPerLayoutSide;
    return plan.layout({grid::floorDiv(cell.x,n),grid::floorDiv(cell.z,n)});
}

static auto& block(const town::LayoutTile& tile,grid::CellCoord cell) {
    constexpr int n=town::kCellsPerLayoutSide;
    return tile.buildings->cells[std::size_t(grid::floorMod(cell.z,n)*n+grid::floorMod(cell.x,n))];
}

// A mask can consult an adjacent cell's finished footprints without
// recursing into its own mask. Never mutate the shared placements.
static std::vector<Placement> footprints(const town::Plan& plan,grid::CellCoord cell,
                                         const std::shared_ptr<const town::LayoutTile>& tile) {
    if (!tile) return buildPlacements(plan,cell);
    auto& entry=block(*tile,cell);
    std::call_once(entry.ready,[&] { entry.buildings=buildPlacements(plan,cell); });
    return entry.buildings;
}

std::vector<Placement> planCell(const town::Plan& plan, grid::CellCoord cell) {
    const auto tile=sourceTile(plan,cell);
    auto out=footprints(plan,cell,tile);
    if (out.empty() || plan.showcase()!=town::Showcase::None) return out;
    const auto survey=[&] {
        return backlane::screens(cell,out,[&](grid::CellCoord other) {
            return footprints(plan,other,sourceTile(plan,other));
        });
    };
    const auto apply=[&](const auto& masks) {
        for (std::size_t i=0;i<masks.size();++i) out[i].alleyWalls=masks[i];
    };
    if (tile) {
        auto& entry=block(*tile,cell);
        std::call_once(entry.alleyReady,[&] { entry.alleyWalls=survey(); });
        apply(entry.alleyWalls);
    } else apply(survey());
    return out;
}

}
