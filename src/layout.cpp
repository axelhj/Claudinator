#include "layout.hpp"
#include "esplanade_clearance.hpp"
#include "district_access.hpp"
#include "district_junctions.hpp"
#include "district_shapes.hpp"
#include "district_streets.hpp"
#include "plan.hpp"
#include "province_clearance.hpp"
#include "regional_style.hpp"
#include "historic_quarter.hpp"
#include "noise.hpp"
#include "parking_sites.hpp"
#include "public_sites.hpp"
#include "rng.hpp"
#include "outlying_streets.hpp"
#include "rural_surface.hpp"
#include "country_homes.hpp"
#include "street_setback.hpp"
#include "village_tile.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>
namespace town {
namespace {
void connectStreet(RoadNet& net, const Plan& plan, const StreetSetback& setback, std::size_t collector, std::size_t targetBegin,
                   std::size_t targetEnd, int town, bool seam = false) {
    const auto& land = plan.island();
    const auto& road = net.roads[collector];
    glm::dvec2 a, b;
    double best = 660.0;
    std::size_t target = net.roads.size(), segment = 0;
    for (const bool back : {false, true}) {
        if (seam && !back) continue;                                               
        const auto from = back ? road.pts.back() : road.pts.front();
        const auto along = glm::normalize(from - (back ? road.pts[road.pts.size() - 2] : road.pts[1]));
        for (std::size_t j = targetBegin; j < targetEnd; ++j) {
            const Road& next = net.roads[j];
            if (next.kind == RoadKind::Highway || (!seam && next.kind == RoadKind::Street)) continue;
            if (seam && next.hood < 0 && next.kind != RoadKind::Arterial) continue;
            for (std::size_t k = 1; k < next.pts.size(); ++k) {
                const glm::dvec2 p = next.pts[k - 1], d = next.pts[k] - p;
                const double len2 = glm::dot(d, d);
                if (len2 < 1e-6) continue;
                const glm::dvec2 q = p + d * std::clamp(glm::dot(from - p, d) / len2, 0.0, 1.0);
                const double gap = glm::distance(from, q);
                if (gap <= 8.0 || gap >= best) continue;
                const auto link = (q - from) / gap;
                if (glm::dot(along, link) < 0.26) continue;
                if (std::abs(glm::dot(glm::normalize(d), link)) > 0.91) continue;
                const auto* park = plan.metroPark(layoutAt((q + from) * .5));
                if (park && segmentDistance(park->centre, from, q) < 52.) continue;
                if (!setback.clearOfAirfields(from,q,20.) || crossesInterchange(plan.roads(),from,q)) continue;
                a = from, b = q, best = gap, target = j, segment = k;
            }
        }
    }
    if (target == net.roads.size()) return;
    if (const auto* lake=districtBasin(plan,layoutAt((a+b)*.5));
        lake && segmentDistance(lake->centre,a,b)<lake->reach()+11.) return;
    for (int i = 0; i <= 8; ++i) {
        const glm::dvec2 p = glm::mix(a, b, i / 8.0);
        if (land.shore(p) < 70.0 || plan.waterReserved(p, 14.0) || slopeAt(land, p) > 0.14 || plan.onAirfield(p, 20.0) ||
            plan.onHarbour(p, 20.0) || plan.nearRail(p, 25.0)) return;
    }
    auto& points = net.roads[target].pts;
    if (glm::distance(points[segment - 1], b) > 1e-6 && glm::distance(points[segment], b) > 1e-6)
        points.insert(points.begin() + std::ptrdiff_t(segment), b);
    net.roads.push_back({RoadKind::Collector, 9.0, 2.0, -1, false, {a, b}, 0, town});
}
}              

std::vector<Road> metroSeams(const Plan& plan, glm::ivec2 cell) {
    std::vector<Road> roads;
    const auto* district = plan.metro().tile(cell);
    const auto urban = [](const DistrictTile* d) {
        return d && d->use != District::Docks && d->use != District::Airport;
    };
    if (!urban(district)) return roads;
    if (plan.metro().metros()[district->metro].areas.empty()) return blocks::gridSeams(plan,*district);
    const auto lo = glm::dvec2(cell) * kLayoutSize;
    for (const glm::ivec2 dir : {glm::ivec2{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
        const auto* neighbour = plan.metro().tile(cell+dir);
        if (!urban(neighbour) || neighbour->metro != district->metro) continue;
        const bool horizontal = dir.x != 0;
        const auto base = glm::min(cell,cell+dir);
        Rng r(rng::hash(plan.seed(), 0x5E4A, base.x, base.y, int(horizontal)));
        const glm::dvec2 normal(dir);
        const auto begin=roads.size();
        for (float slot : {.19f, .51f, .82f}) {
            const double offset = (slot + r.uniform(-.045f, .045f)) * kLayoutSize;
            const glm::dvec2 tangent(-normal.y, normal.x);
            const auto across = glm::normalize(normal + tangent * double(r.uniform(-.22f, .22f)));
            const auto seam = lo + (horizontal ? glm::dvec2(dir.x > 0 ? kLayoutSize : 0.0, offset)
                                               : glm::dvec2(offset, dir.y > 0 ? kLayoutSize : 0.0));
            constexpr double reach = 350.0;
            const auto clear = [&](glm::dvec2 p) {
                return plan.island().shore(p) >= 180.0 && !plan.onAirfield(p, 40.0) &&
                       !plan.onHarbour(p, 35.0) && !plan.nearRail(p, 55.0);
            };
            bool build = true;
            double prior = 0.;
            for (int k = -8; k <= 8 && build; ++k) {
                const auto p = seam + across * (reach * k / 8.0);
                if (!clear(p)) { build=false; break; }
                const double h = plan.island().ground(p);
                build = k==-8 || std::abs(h - prior) / (reach / 8.0) <= kMetroArterialGrade;
                prior = h;
            }
            if (!build || crossesInterchange(plan.roads(),seam-across*reach,seam+across*reach)) continue;
            const int town = plan.metro().metros()[district->metro].town;
            roads.push_back({RoadKind::Collector, 9.0, 2.0, -1, false,
                                 {seam, seam - across * (reach / 2.0), seam - across * reach}, 0, town});
        }
        if (roads.size()==begin)
            blocks::hillsideSeam(roads,plan,cell,dir,plan.metro().metros()[district->metro].town);
    }
    return roads;
}

District settlementDistrict(const Plan& plan, glm::ivec2 cell) {
    if (plan.villageAt(cell) >= 0) return District::Suburb;
    const auto at = layoutCentre(cell);
    if (plan.frame().streaming && province::wilderness(plan.island(),at)) return District::Rural;
    if (plan.island().massif().reserves(at,kLayoutSize*.71) || plan.metro().reserveAt(cell)!=ReserveUse::None) return District::Rural;
    if (const auto& lake = plan.lake();
        lake && glm::all(glm::lessThan(at - kLayoutSize * 0.5, lake->hi)) &&
                glm::all(glm::greaterThan(at + kLayoutSize * 0.5, lake->lo))) return District::Rural;
    Rng rng(rng::hash(plan.seed(), 0x5E771E, cell.x, cell.y));
    const float chance = rng.uniform();
    if (chance > .14f) return District::Rural;
    const auto& land = plan.island();
    const double trade = noise::fbm(rng::hash(plan.seed(), 0x7ADE), at / 23500.0, 3);
    if (chance > .045f + .095f * std::clamp(trade + .5, 0.0, 1.0) ||
        !plan.bounds().contains(grid::cellAt(at.x, at.y)) || land.shore(at) < 550.0 ||
        slopeAt(land, at) > .15 || hoodAt(land, plan.hoods(), at).hood >= 0 ||
        plan.onAirfield(at, 560.0) || plan.onHarbour(at, 440.0) || plan.nearRail(at, 440.0))
        return District::Rural;
    constexpr std::array types{District::Farmstead, District::Suburb, District::Upscale};
    std::array weights{.38f, .49f, .13f};
    float total = 0.0f;
    for (std::size_t i = 0; i < types.size(); ++i) {
        for (const glm::ivec2 d : {glm::ivec2{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
            const auto* neighbour = plan.metro().tile(cell + d);
            weights[i] *= plan.cityPlan().adjacency(types[i], neighbour ? neighbour->use : District::Rural);
        }
        total += weights[i];
    }
    float pick = rng.uniform() * total;
    for (std::size_t i = 0; i < types.size(); ++i) {
        pick -= weights[i];
        if (pick < 0.0f) return types[i];
    }
    return District::Rural;
}
namespace {
LayoutTile buildTile(const Plan& plan, glm::ivec2 cell) {
    LayoutTile out{};
    out.cell = cell;
    const glm::dvec2 lo = glm::dvec2(cell) * kLayoutSize, hi = lo + kLayoutSize;
    const auto& metro = plan.metro();
    const auto* district = metro.tile(cell);
    const District use = out.use = district ? district->use : settlementDistrict(plan, cell);
    RoadNet& net = out.streets;
    for (const std::size_t id : metro.roadsIn(cell)) {
        const MetroRoad& route = metro.roads()[id];
        glm::dvec2 a = route.a, b = route.b;
        if (!cropLine(a, b, lo, hi)) continue;
        const bool arterial = route.kind == MetroRoadKind::Arterial;
        net.roads.push_back({arterial ? RoadKind::Arterial : RoadKind::Highway, arterial ? 15.0 : kHighwayWidth,
                             arterial ? 2.5 : 0.0, -1, false, {a}, 0, metro.metros()[route.metro].town});
        const int steps = int(std::ceil(glm::distance(a, b) / 80.0));
        for (int k = 1; k < steps; ++k) net.roads.back().pts.push_back(glm::mix(a, b, double(k) / steps));
        net.roads.back().pts.push_back(b);
    }
    const std::size_t first = net.roads.size();
    if (const int hood = plan.villageAt(cell); hood >= 0) {
        auto village = villageTile(plan, std::move(out), hood);
        joinDistrict(village.streets, plan.roads(), (lo + hi) * .5, kLayoutSize * .5);
        return village;
    }
    if (use == District::Farmstead) {
        const auto farm = plan.farmAt(layoutCentre(cell));
        const auto a=farm.site+farm.v*44., b=a+farm.v*135., gate=farm.site+farm.v*18.;
        if (!crossesInterchange(plan.roads(),gate,b) && layoutAt(gate)==cell && layoutAt(a)==cell && layoutAt(b)==cell && plan.island().shore(b)>160. &&
            slopeAt(plan.island(), a) < .10 && slopeAt(plan.island(), b) < .10) {
            farmApproach(net,plan,cell,farm,gate,a,b,dirtAccess(plan,farm.site,farm.seed));
        }
        if (!connectOutlyingStreets(net, plan, cell, first, true)) {
            net.roads.resize(first);
            out.use = District::Rural;
        } else {
            // Keep the junction outside the farmyard and continue in a
            // straight line to the concrete lane between the two doors.
            auto& lane=net.roads[first].pts;
            lane.insert(lane.begin(),gate);
        }
    } else if (use != District::Rural && use != District::Docks && use != District::Airport) {
        auto seams = metroSeams(plan, cell);
        for (auto& road : seams) net.roads.push_back(std::move(road));
        const std::size_t seamEnd = net.roads.size();
        const auto& land = plan.island();
        const int town = district ? metro.metros()[district->metro].town : 0;
        const bool tallDistrict = use == District::InnerResidential || use == District::Midtown;
        const auto zone = land.jungle() && use!=District::Industrial ? grid::Zone::Residential :
            tallDistrict ? grid::Zone::Downtown : districtZone(use);
        const auto salt = rng::hash(plan.seed(), 0xD157, cell.x, cell.y);
        Rng r(salt);
        auto& hoods = out.hoods;
        const auto* park = plan.metroPark(cell);
        const auto* basin=districtBasin(plan,cell);
        hoods.push_back(outsideHood(plan,cell));
        const int count = district ? 4 : use == District::Commercial ? 3 : use == District::Industrial ? 2 : 1;
        const double pitch = kLayoutSize / count;
        for (int z = 0; z < count; ++z)
            for (int x = 0; x < count; ++x) {
                const double jx = r.uniform(0.39f, 0.61f), jz = r.uniform(0.39f, 0.61f);
                const glm::dvec2 p = lo + pitch * glm::dvec2(x + jx, z + jz);
                if ((park && park->coverage(p) > 0.35f) || (district && metro.builtCoverage(p) < .15f)) continue;
                if (basin && glm::distance(p,basin->centre)<basin->reach()+10.) continue;
                if (land.shore(p)<180. || plan.onAirfield(p,200) || plan.onHarbour(p,180) || plan.nearRail(p,180)) continue;
                const double slope=slopeAt(land,p);
                if (slope>(zone==grid::Zone::Residential ? kMaxBuildSlope : .14) || hoodAt(land,plan.hoods(),p).hood>=0) continue;
                Neighbourhood hood;
                hood.centre = p;
                hood.town = town;
                hood.angle = double(r.below(12)) * std::numbers::pi / 12.0;
                hood.reach = district || count > 1 ? pitch * r.uniform(0.59f, 0.70f) : r.uniform(150.0f, 375.0f);
                hood.zone = zone;
                hood.mediterranean = district && zone!=grid::Zone::Industrial &&
                    mediterraneanSun(plan,metro.metros()[district->metro].centre)>.5f;
                if (hood.mediterranean) iberianQuarter(hood,metro.metros()[district->metro],cell,x,z,salt);
                else if (district && zone == grid::Zone::Downtown)
                    hood.oldTown = historicBlocks(salt, layoutAt(metro.metros()[district->metro].centre) == cell, x, z);
                if(district && !land.jungle() && hood.site==PublicSite::None && !hood.oldTown && !hood.mediterranean &&
                   ((zone==grid::Zone::Downtown && x==1 && z==2) ||
                    (zone!=grid::Zone::Industrial && land.shore(p)<1150. && (x+z)%3==0))) {
                    hood.avenue=true;
                    hood.site=PublicSite::Paseo;
                }
                hood.density = use == District::Upscale ? .55f : use == District::Industrial ?
                    (rng::hash(salt,x,z,0xF47)%5==0 ? .43f : 1.f) : .90f;
                if (hood.oldTown || hood.avenue) hood.density=1.15f;
                hood.dense = use == District::InnerResidential;
                hood.village = !district && zone == grid::Zone::Residential && use != District::Upscale;
                hood.suburb = zone == grid::Zone::Residential && !hood.dense && !hood.village;
                if (hood.suburb) {
                    hood.reach *= 1.06 + .2*double(rng::hash(salt,x,z)%101)/100.;
                    if (district && use==District::Suburb && slope<.08) hood.density=1.05f;
                }
                if (zone == grid::Zone::Downtown) hood.centreReach = pitch * 0.41;
                hoods.push_back(hood);
            }
        const StreetSetback setback(plan,(lo+hi)*.5,kLayoutSize,basin);
        auto joined=district ? blocks::design(plan,out,metro.metros()[district->metro],salt,setback,park)
                                   : std::vector<std::vector<Road>>{};
        for (int i = 1; i < int(hoods.size()); ++i) {
            std::optional<SquareSite> square;
            const std::size_t first = net.roads.size();
            if (hoods[i].districtGroup || hoods[i].polygonSides) {
                for (Road& road:joined[i]) net.roads.push_back(std::move(road));
            } else for (Road& road : buildStreets(land, hoods, i, square, salt)) {
                if (road.pts.size() < 2) continue;
                for (auto& p : road.pts) p = glm::clamp(p, lo + 4.0, hi - 4.0);
                road.pts.erase(std::unique(road.pts.begin(), road.pts.end()), road.pts.end());
                if (road.pts.size() < 2) continue;
                setback.trim(road, park);
                if (road.pts.size()<2) continue;
                road.town = town;
                net.roads.push_back(std::move(road));
            }
            if (first<net.roads.size() && !hoods[i].districtGroup && !hoods[i].polygonSides)
                connectStreet(net,plan,setback,first,0,first,town);
            if (square && (!basin || (glm::distance(square->centre,basin->centre)>basin->reach()+glm::length(square->size)*.5 &&
                                     glm::distance(square->civic,basin->centre)>basin->reach()+glm::length(square->civicSize)*.5)))
                net.squares.push_back(*square);
        }
        const std::size_t localEnd = net.roads.size();
        const bool shared=std::any_of(hoods.begin(),hoods.end(),[](const auto& h){return h.districtGroup || h.polygonSides;});
        for (std::size_t i = first; i < seamEnd; ++i)
            if (!shared || !blocks::meetsNeighbourhood(net,i,seamEnd,localEnd))
                connectStreet(net,plan,setback,i,seamEnd,localEnd,town,true);
        if (!district && (use == District::Suburb || use == District::Upscale)) {
            if (!connectOutlyingStreets(net, plan, cell, first)) {
                net.roads.resize(first);
                net.squares.clear();
                hoods.resize(1);
                out.use = District::Rural;
            }
        } else nodeCrossings(net, false);
    }
    if (!net.roads.empty()) {
        joinDistrict(net, plan.roads(), (lo + hi) * .5, kLayoutSize * .5);
        connectFrontages(net,plan,lo,hi);
        blocks::connectBlocks(plan,out);
        if (plan.frame().streaming) province::retainFrontages(plan,out);
        esplanade::clearApproaches(net,plan.roads());
    }
    return out;
}
void populatePlots(const Plan& plan, LayoutTile& out) {
    if (out.use == District::Rural && out.streets.roads.empty() && settlementDistrict(plan, out.cell) == District::Rural) {
        std::call_once(out.buildings->plotsReady, [&] { countryHomes(plan, out); });
        return;
    }
    if (out.hoods.size() <= 1) return;
    std::call_once(out.buildings->plotsReady, [&] {
        const auto& land = plan.island();
        const auto& metro = plan.metro();
        const auto* district = metro.tile(out.cell);
        const auto* park = plan.metroPark(out.cell);
        const auto* basin=districtBasin(plan,out.cell);
        const glm::dvec2 lo = glm::dvec2(out.cell) * kLayoutSize, hi = lo + kLayoutSize;
        const int village = plan.villageAt(out.cell);
        // Most tiles lie outside every regional neighbourhood. Their
        // plots cannot overlap a regional plot, even at the outer edge.
        const bool overlap=std::any_of(plan.hoods().begin(),plan.hoods().end(),[&](const auto& hood) {
            const double radius=std::max(kRingMaxRadius+kPastRing,1.5*hood.reach);
            return glm::all(glm::greaterThanEqual(hood.centre,lo-radius)) &&
                   glm::all(glm::lessThanEqual(hood.centre,hi+radius));
        });
        auto plots = buildPlots(land, out.hoods, out.streets, true, out.mergedLots);
        const auto spans = bridgeReservations(plan, lo, hi);
        auto links = plan.countryRoads(lo - 18.0, hi + 18.0);
        const auto& regional = plan.roads();
        for (std::size_t i = 0; i < regional.roads.size(); ++i)
            if (regional.near(i, (lo + hi) * .5, kLayoutSize * .5 + 18.0))
                links.roads.push_back({&regional.roads[i], i});
        std::erase_if(plots, [&](const Plot& p) {
            if (p.hood == 0 || p.square || p.civic || (district && metro.builtCoverage(p.centre) < .25f)) return true;
            for (const auto& ref : links.roads)
                if (!footprintClearOfRoad(p.centre, p.front, p.size * 0.5 + kPlotGap, *ref.road)) return true;
            if (park && park->coverage(p.centre) > 0.30f) return true;
            if (basin && glm::distance(p.centre,basin->centre)<basin->reach()+glm::length(p.size)*.5) return true;
            for (int i = 0; i < 4; ++i) {
                const glm::dvec2 q = p.corner(i);
                const int owner = overlap ? hoodAt(land, plan.hoods(), q).hood : -1;
                if (std::any_of(spans.begin(), spans.end(), [&](const auto& span) {
                        return segmentDistance(q, span.a, span.b) <= span.width;
                    })) return true;
                if (q.x < lo.x || q.x >= hi.x || q.y < lo.y || q.y >= hi.y ||
                    (park && park->coverage(q) > 0.46f) ||
                    plan.onAirfield(q, 4) || plan.onHarbour(q, 8) || plan.nearRail(q, 10) || (owner >= 0 && owner != village)) return true;
            }
            return false;
        });
        if (plan.frame().streaming && village>=0) province::villageGreen(plots);
        if (out.use != District::InnerResidential) reserveParking(plots, land, nullptr, &out.streets);
        for (auto& plot : plots)
            if (plot.parking != ParkingUse::None && !parkingClearOfRoads(plot, plan.roads())) plot.parking = ParkingUse::None;
        if (district && (out.use==District::Downtown || out.use==District::InnerResidential))
            centreGarden(plots,out.hoods,land);
        if (district) blocks::designParcels(plots,out,metro.metros()[district->metro],land.jungle());
        decltype(out.byCell) byCell;
        for (std::uint32_t i = 0; i < plots.size(); ++i) {
            const auto& p = plots[i].centre;
            byCell[grid::key(grid::cellAt(p.x, p.y))].push_back(i);
        }
        out.byCell = std::move(byCell);
        out.plots = std::move(plots);
    });
}
}              

grid::Zone districtZone(District district) {
    switch (district) {
        case District::Downtown: return grid::Zone::Downtown;
        case District::Midtown: case District::Commercial: return grid::Zone::Office;
        case District::Industrial: case District::Docks: return grid::Zone::Industrial;
        case District::InnerResidential: case District::Upscale: case District::Suburb: return grid::Zone::Residential;
        default: return grid::Zone::Rural;
    }
}

std::shared_ptr<const LayoutTile> LayoutCache::get(const Plan& plan, glm::ivec2 cell, bool plots) const {
    const auto& metro = plan.metro();
    if (!metro.tile(cell) && metro.roadsIn(cell).empty() && settlementDistrict(plan, cell) == District::Rural &&
        (!plots || plan.showcase() != Showcase::None)) return {};
    const std::uint64_t key = ruralTileKey(plan,cell);
    Shard& shard = shards_[rng::hash(plan.seed(), cell.x, cell.y) % shards_.size()];
    std::unique_lock lock(shard.mutex);
    if (const auto found = shard.entries.find(key); found != shard.entries.end()) {
        found->second.used = ++shard.clock;
        const auto tile = found->second.tile;
        lock.unlock();
        if (plots) populatePlots(plan, *tile);
        return tile;
    }
    if (shard.entries.size() == 24) {
        const auto old = std::min_element(shard.entries.begin(), shard.entries.end(),
            [](const auto& a, const auto& b) { return a.second.used < b.second.used; });
        shard.entries.erase(old);
    }
    auto tile = std::make_shared<LayoutTile>(buildTile(plan, cell));
    shard.entries.emplace(key, Entry{tile, ++shard.clock});
    lock.unlock();
    if (plots) populatePlots(plan, *tile);
    return tile;
}
}                   
