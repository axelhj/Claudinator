#include "plan.hpp"
#include "province_survey.hpp"
#include "farm_water.hpp"
#include "station_clearance.hpp"
#include "survey.hpp"
#include "plan_sites.hpp"
#include "road_runs.hpp"
#include "continental_links.hpp"
#include "continental_grades.hpp"
#include "parking_sites.hpp"
#include "backcountry_bases.hpp"
#include "beach_villages.hpp"
#include "regional_cities.hpp"
#include "archipelago.hpp"
#include "outer_islands.hpp"
#include "intercity.hpp"
#include "service_sites.hpp"
#include "outposts.hpp"
#include "local_routes.hpp"
#include "mountain_roads.hpp"
#include "woodland_streams.hpp"
#include "desert_oases.hpp"
#include "district_lakes.hpp"
#include "road_finalize.hpp"
#include "rng.hpp"
#include <algorithm>
#include <array>
#include <future>
namespace town {
// Assign gameplay only after the network, neighbourhoods and lots exist.
// No district is built or reordered to make it the starting location.
static int chooseStarter(const Plan& plan) {
    std::vector<int> streets(plan.towns().size());
    // Favour a plaza within a short walk of the centre over a satellite square.
    std::vector<int> square(streets.size());
    for (const auto& p:plan.plots()) if (p.square && std::size_t(p.hood)<plan.hoods().size()) {
        const auto id=std::size_t(plan.hoods()[p.hood].town);
        if (id>=square.size()) continue;
        const bool central=glm::distance(p.centre,plan.towns()[id].centre)<600.;
        square[id]=std::max(square[id],central ? 4 : 2);
    }
    for (const auto& r:plan.roads().roads) if (std::size_t(r.town)<streets.size() && r.sidewalk>0. && r.pts.size()>1)
        ++streets[r.town];
    int best=0;
    const auto home=plan.frame().streaming ? province::startingWindow(plan.frame()).province : province::Key{};
    std::pair<int,std::uint64_t> score{};
    for (int i=0;i<int(plan.towns().size());++i) {
        const auto& t=plan.towns()[i];
        if (!t.city || t.far || !t.hoods || !streets[i] || (!plan.frame().streaming && plan.island().mainShore(t.centre)<0.)) continue;
        const bool central=plan.frame().streaming && province::cell(t.centre)==home;
        const int quality=(central ? 8 : 0)+square[i]+(streets[i]>=6 ? 1 : 0);
        const auto key=plan.frame().streaming ? rng::hash(plan.seed(),0x57A27,int(t.centre.x),int(t.centre.y)) :
                                              rng::hash(plan.seed(),0x57A27,i);
        const auto value=std::pair{quality,key};
        if (value>score) best=i,score=value;
    }
    return best;
}

Plan::Plan(std::uint64_t seed) : Plan(RegionFrame{.worldSeed = seed, .terrainSeed = seed}) {}
Plan::Plan(const RegionFrame& frame, std::shared_ptr<const CityPlan> cityPlan, Survey* survey)
    : cityPlan_(std::move(cityPlan)), frame_(frame),
      island_([&] {
          if (survey) survey->advance(Survey::Phase::Coast);
          if (frame.streaming) return province::terrainBase(frame);
          terrain::Island land(frame.terrainSeed, frame.coreBounds(),
                               frame.population >= 3000000 ? 48000.0 : terrain::kMainlandRadius, frame.home());
          if (frame.planetary) land.setPlanet();
          if (frame.jungle()) land.setJungle();
          if (frame.desert()) { land.setDesert(); return land; }
          if (frame.home()) land.placeMassif();
          auto basin = land;
          if (frame.home()) basin.extendMainland();
          land.setWatershed(terrain::buildWatershed(basin));
          if (frame.home()) land.setLake(buildLake(land));
          auto channels=terrain::addInlandWater(land);
          // Those rivers already follow the final mainland profile.
          // Lowering the old floodplain again would leave them aloft.
          if (frame.home()) channels.clearBasins();
          land.setWatershed(std::move(channels));
          return land;
      }()) {
    if (frame.streaming) buildProvinces(survey);
    else buildReference(frame,survey);
    if (survey) survey->advance(Survey::Phase::Tracks);
    auto tracks = std::async(std::launch::async, [this,survey] { return buildTracks(*this,survey); });
    tracks_ = tracks.get();
    if (survey) survey->check();
    sites_->index(tracks_);
    for (const Track& t : tracks_) farmsteads_.insert(grid::pack(t.farmI, t.farmJ));
    // Reserve the through alignment along with the other permanent
    // routes, before extra ridges, stream beds or pads can cut it off.
    if (!frame.streaming) regional::running::survey(*this,localRail_);
    terrain::ReliefMask relief;
    const auto protect = [&](glm::dvec2 p, double radius) { relief.protect(p - radius, p + radius); };
    const auto protectSegment = [&](glm::dvec2 a, glm::dvec2 b, double radius) {
        const int count = std::max(1, int(std::ceil(glm::distance(a, b) / 400.0)));
        for (int j = 0; j <= count; ++j) protect(glm::mix(a, b, double(j) / count), radius);
    };
    const auto protectPath = [&](const std::vector<glm::dvec2>& points, double radius) {
        for (std::size_t i = 1; i < points.size(); ++i) protectSegment(points[i - 1], points[i], radius);
    };
    for (const auto& hood : hoods_) protect(hood.centre, hood.reach + 180.0);
    for (const auto& [key, district] : metro_.districts())
        if (district.use != District::Rural) protect(layoutCentre(district.cell), kLayoutSize * 0.5 - 0.01);
    for (const auto& road : metro_.roads()) protectSegment(road.a, road.b, 120.0);
    for (const auto& road : roads_.roads) protectPath(road.pts, road.halfCorridor() + 120.0);
    for (const auto& track : tracks_) protectPath(track.pts, 120.0);
    for (const auto& field : airfields_) protect(field.centre, field.length * 0.5 + field.apronTo() + 150.0);
    for (const auto& p : rail_.pts) protect(p, 160.0);
    for (const auto& line:sites_->expressRoutes) for (auto p:line.pts) protect(p,160.);
    // The start of a regional line can move by any number of samples
    // when an adjacent section enters the window. Sampling every sixth
    // point made the relief mask, and nearby streams, jump by a tile.
    for (const auto& line : localRail_.lines)
        for (std::size_t k=0;k<line.route.pts.size();k+=frame.streaming ? 1 : 6)
            protect(line.route.pts[k],200.);
    for (const auto& r : island_.watershed().reaches())
        protectSegment(r.from.position, r.to.position, 1.6*std::max(r.from.halfWidth,r.to.halfWidth) + 230.);
    island_.setReliefMask(std::move(relief));
    mountain::add(*this, roads_, roadAccess_,sites_->expressRoutes);
    runs_=std::make_shared<RoadRuns>(roads_);
    island_.setRoadCuts(roadCuts(roads_, island_));
    if (survey) survey->advance(Survey::Phase::Parks);
    reserveDistrictLakes(*this,island_,sites_->expressRoutes);
    planMetroParks();
    if (survey) survey->check();
    removeRoadConflicts(plots_, *this);
    studios_ = reserveStudios(island_, plots_);
    if (frame.planetary) starter_=chooseStarter(*this);
    if (!studios_.empty()) {
        const auto nearest=[&](const auto& a,const auto& b) {
            return glm::distance(startCentre(),a.centre)<glm::distance(startCentre(),b.centre);
        };
        station_=frame.planetary ? *std::min_element(studios_.begin(),studios_.end(),nearest) : studios_.front();
    }
    reserveParking(plots_, island_, &rail_, &roads_);
    for (std::uint32_t i = 0; i < plots_.size(); ++i)
        plotIndex_[grid::key(grid::cellAt(plots_[i].centre.x, plots_[i].centre.y))].push_back(i);
    for (auto& plot : plots_)
        if (plot.parking != ParkingUse::None && !parkingClearOfRoads(plot, roads_)) plot.parking = ParkingUse::None;
    if (survey) survey->advance(Survey::Phase::Water);
    stops_=serviceSites(*this);
    if (frame.desert()) desert::survey(*this,island_); else streams::survey(*this,island_,sites_->expressRoutes);
    if (!frame.streaming && frame.home()) archipelago::scatter(*this,island_);
    if (survey) survey->advance(Survey::Phase::Services);
    outposts_=remoteBarracks(*this);
    if (survey) survey->check();
    planShowrooms();
    if (survey) survey->advance(Survey::Phase::Stations);
    if (!frame.streaming) regional::survey(*this,localRail_,island_);
    if (!frame.desert()) waterfronts_.survey(*this);
    if (frame.planetary && !frame.desert()) island_.setSmallLakes(std::make_shared<terrain::SmallLakes>(*this,sites_->expressRoutes));
    if (survey) survey->advance(Survey::Phase::Ready);
}

void Plan::buildReference(const RegionFrame& frame,Survey* survey) {
    hoods_=placeNeighbourhoods(island_);
    towns_=placeTowns(island_,hoods_,frame.population);
    airfields_=placeAirfields(island_,hoods_,towns_,frame.home());
    if (!frame.planetary && !frame.home() && !frame.desert()) metro_=buildMetros(island_,towns_,frame.bounds,airfields_);
    harbours_=placeHarbours(island_,frame.bounds,hoods_,airfields_,towns_,metro_);
    roads_=buildRoads(island_,hoods_,towns_,airfields_,&harbours_);
    if (survey) survey->advance(Survey::Phase::Roads);
    addRiverBridges(roads_, island_);
    auto plots = std::async(std::launch::async, [this] { return buildPlots(island_, hoods_, roads_); });
    rail_ = buildRailway(island_, hoods_, towns_, airfields_, roads_);
    plots_ = plots.get();
    island_.carve(railCut(rail_));
    std::erase_if(plots_, [&](const Plot& p) {                           
        for (int k = 0; k < 4; ++k)
            if (nearRail(p.corner(k), 8.0) || waterReserved(p.corner(k), 14.0)) return true;
        return nearRail(p.centre, 8.0) || onHarbour(p.centre, 20.0) || waterReserved(p.centre, 14.0);
    });
    const bool continental=frame.planetary || frame.home() || frame.desert();
    if (continental) extendMainland(island_,hoods_);
    const auto outerFields = placeContinentalAirfields(island_, frame.bounds, !continental);
    airfields_.insert(airfields_.end(), outerFields.begin(), outerFields.end());
    addContinentalRoads(roads_, island_, airfields_, rail_);
    if (continental) {
        metro_ = connectedMetro(roads_, island_, towns_, frame.bounds, airfields_, frame.jungle() ? 17500 : 650000, island_.mainCentre());
        const auto inlandEdge = island_.mainCentre() - island_.beachDir() * 312000.0;
        metro_.append(connectedMetro(roads_, island_, towns_, frame.bounds, airfields_, frame.jungle() ? 13500 : 1250000, inlandEdge));
    }
    if (survey) survey->advance(Survey::Phase::Villages);
    const int firstOuterHood = int(hoods_.size());
    if (continental) {
        nodeCrossings(roads_);
        joinContinentalRoads(*this, roads_);
        addRegionalCities(metro_, roads_, island_, towns_, frame.bounds, airfields_, this);
        addContinentalVillages(*this, roads_, hoods_, towns_);
        addPortCities(island_,frame.bounds,hoods_,towns_,airfields_,harbours_,metro_,roads_);
        addAirportCities(*this,metro_,roads_,towns_,hoods_);
    } else addRegionalCities(metro_, roads_, island_, towns_, frame.bounds, airfields_);
    if (survey) survey->check();
    addAirportVillages(*this, roads_, hoods_, towns_);
    addRiverVillages(*this, roads_, hoods_, towns_);
    addBeachVillages(*this, roads_, hoods_, towns_);
    if (survey) survey->check();
    if (continental) connectRemoteCities(*this, roads_);
    villageAccess(*this,roads_);
    addCargoHarbours(*this,island_,roads_,harbours_);
    nodeCrossings(roads_);
    if (continental) { settleDeadEnds(roads_); nodeCrossings(roads_); }
    if (frame.home()) archipelago::add(*this,island_,roads_,hoods_,towns_,plots_,harbours_);
    addBackcountryBases(*this,island_,roads_,airfields_);
    if (survey) survey->advance(Survey::Phase::Rail);
    // After ports and airfields are final, all subsequent site tests
    // and streamed cells can share one immutable spatial index.
    sites_=std::make_shared<PlanSites>(airfields_,harbours_,800.);
    finalizeRoads(roads_, island_, towns_.size(), true);
    addRiverBridges(roads_, island_);
    addInterchanges(roads_, *this);
    for (int i = firstOuterHood; i < int(hoods_.size()); ++i) {
        if (!hoods_[i].village) continue;
        const auto tile = layoutAt(hoods_[i].centre);
        villageIndex_.emplace(grid::pack(tile.x, tile.y), i);
    }
    island_.carve({});
    gradeRailway(rail_, island_, roads_,this);
    island_.carve(railCut(rail_));
    {
        RoadComponents network(roads_);
        std::unordered_set<std::size_t> access{network.root(0), mainlandBackbone(roads_, network)};
        for (const auto& field : airfields_)
            if (const auto gate = network.rootAt(field.gate())) access.insert(*gate);
        roadAccess_.resize(roads_.roads.size());
        for (std::size_t i = 0; i < roadAccess_.size(); ++i) roadAccess_[i] = access.contains(network.root(i));
    }
}
Land Plan::land(glm::dvec2 p) const {
    if (showcase_ != Showcase::None) return {.cultivation = 0.0};
    Land cover = landAt(island_, roads_, p);
    const auto tile = layoutAt(p);
    const auto reserve = metro_.reserveAt(tile);
    if (reserve != ReserveUse::None && cover.cultivation < 1.0) {
        if (reserve == ReserveUse::Fields) {
            cover.cultivation = std::max(cover.cultivation, 1.0 - glm::smoothstep(85.0, 170.0, island_.height(p)));
        } else {
            cover.cultivation *= 0.20;
        }
        cover.heath *= 0.42;
    }
    if (cover.cultivation < .5 && !metro_.tile(tile) && settlementDistrict(*this, tile) == District::Farmstead) {
        const auto farm = farmAt(layoutCentre(tile));
        if (farmstead(farm)) {
            const double distance = glm::distance(p, farm.site);
            cover.cultivation = std::max(cover.cultivation, 1.0 - glm::smoothstep(220.0, 430.0, distance));
            cover.heath *= 1.0 - cover.cultivation;
        }
    }
    return cover;
}
bool Plan::farmstead(const Farm& f) const {
    if (farmsteads_.contains(grid::pack(f.i, f.j))) return true;
    const auto tile = layoutAt(f.site);
    if (metro_.tile(tile) || settlementDistrict(*this,tile)!=District::Farmstead) return false;
    const auto site=farmAt(layoutCentre(tile));
    if (f!=site || landAt(island_,roads_,f.site).cultivation>.5 || !farmWater::yard(island_,site)) return false;
    // Only the surveyed gate, including its dry approach to the through
    // road, can supply a yard. An unrelated collector cannot stand in.
    const auto gate=site.site+site.v*18.;
    const auto access=roadLayout(tile);
    return access && std::any_of(access->roads.begin(),access->roads.end(),[&](const Road& r) {
        return r.kind==RoadKind::Collector && r.hood<0 && r.sidewalk==0. && r.pts.size()>1 && r.pts.front()==gate;
    });
}
const std::vector<std::uint32_t>& Plan::plotsIn(grid::CellCoord c) const {
    static const std::vector<std::uint32_t> kNone;
    const auto it = plotIndex_.find(grid::key(c));
    return it == plotIndex_.end() ? kNone : it->second;
}
PlotView Plan::plotsAt(grid::CellCoord cell) const {
    PlotView view;
    for (const std::uint32_t i : plotsIn(cell)) view.plots.push_back({&plots_[i], &hoods_[std::size_t(plots_[i].hood)], int(i)});
    view.tile = layout(layoutAt(grid::cellOrigin(cell) + grid::kCellSize * 0.5));
    if (view.tile) {
        const auto it = view.tile->byCell.find(grid::key(cell));
        if (it != view.tile->byCell.end())
            for (const auto i : it->second) {
                const Plot& plot = view.tile->plots[i];
                view.plots.push_back({&plot, &view.tile->hoods[std::size_t(plot.hood)], -int(i) - 2});
            }
    }
    return view;
}
grid::Zone Plan::zoneAt(glm::dvec2 p) const {
    const Region r = hoodAt(island_, hoods_, p);
    if (r.hood < 0) return districtZone(metro_.district(p));
    const Neighbourhood& h = hoods_[std::size_t(r.hood)];
    return h.inCentre(p, kCentreFringe) ? grid::Zone::Downtown : h.zone;
}
std::vector<std::uint8_t> debugMap(const Plan& plan, int size, double half) {
    if (half <= 0.0) half = plan.bounds().mapHalf();
    std::vector<std::uint8_t> rgb = terrain::debugMap(plan.island(), size, true, half);
    const double texel = 2.0 * half / size;
    const auto at = [&](int x, int y) { return glm::dvec2(x + .5, y + .5)*texel - half; };
    constexpr std::array<glm::dvec3, 5> kZone{{{0.85, 0.25, 0.25},              
                                               {0.95, 0.6, 0.2},              
                                               {0.95, 0.9, 0.35},                  
                                               {0.55, 0.45, 0.75},                
                                               {0.0, 0.0, 0.0}}};
    const auto blend = [&](int x, int y, glm::dvec3 c, double a) {
        for (int k = 0; k < 3; ++k) {
            std::uint8_t& v = rgb[(std::size_t(y) * size + x) * 3 + k];
            v = std::uint8_t(std::clamp(glm::mix(v / 255.0, c[k], a), 0.0, 1.0) * 255.0 + 0.5);
        }
    };
    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x) {
            const glm::dvec2 p = at(x, y);
            if (plan.island().shore(p) < 0.0) continue;
            const Region r = hoodAt(plan.island(), plan.hoods(), p);
            if (r.green) blend(x, y, {0.1, 0.3, 0.1}, 0.35);
            else if (r.hood >= 0) blend(x, y, kZone[std::size_t(plan.hoods()[std::size_t(r.hood)].zone)], 0.45);
            const auto tile = layoutAt(p);
            switch (plan.metro().reserveAt(tile)) {
                case ReserveUse::Fields: blend(x, y, {0.72, 0.60, 0.20}, 0.42); break;
                case ReserveUse::Woodland: blend(x, y, {0.13, 0.39, 0.18}, 0.42); break;
                case ReserveUse::River: blend(x, y, {0.10, 0.45, 0.42}, 0.50); break;
                case ReserveUse::None: break;
            }
            if (const auto* district = plan.metro().tile(tile)) {
                const auto zone = districtZone(district->use);
                blend(x, y, kZone[std::size_t(zone)], 0.60);
            }
        }
    const auto lo = layoutAt(glm::dvec2(-half)), hi = layoutAt(glm::dvec2(half));
    if (texel <= kLayoutSize) for (int z = lo.y; z <= hi.y; ++z)
        for (int x = lo.x; x <= hi.x; ++x) {
            if (plan.metro().tile({x, z})) continue;
            const auto use = settlementDistrict(plan, {x, z});
            if (use == District::Rural) continue;
            const glm::ivec2 pixel((layoutCentre({x, z}) + half) / texel);
            if (pixel.x < 0 || pixel.y < 0 || pixel.x >= size || pixel.y >= size) continue;
            blend(pixel.x, pixel.y, use == District::Farmstead ? glm::dvec3(.75, .57, .29) :
                  kZone[std::size_t(districtZone(use))], .85);
        }
    const auto mark = [&](glm::dvec2 p, int r, glm::dvec3 color) {
        const glm::ivec2 c((p + half) / texel);
        for (int y = std::max(0,c.y-r); y <= std::min(size-1,c.y+r); ++y)
            for (int x = std::max(0,c.x-r); x <= std::min(size-1,c.x+r); ++x) blend(x,y,color,1.);
    };
    if (texel > kLayoutSize) {
        for (const auto& a : plan.airfields()) mark(a.centre, a.length >= 3000. ? 3 : 1, {1.,.72,.23});
        for (const auto& h : plan.harbours()) mark(h.shore, 1, {.36,.94,1.});
        return rgb;
    }
    for (const auto& h : plan.hoods()) mark(h.centre,3,{0,0,0});
    auto roads = segments(plan.roads());
    for (const auto& road : plan.metro().roads())
        roads.push_back({road.a, road.b, 0.0,
                         road.kind == MetroRoadKind::Arterial ? RoadKind::Collector : RoadKind::Highway});
    for (const Segment& s : roads) {
        const double len = glm::length(s.b - s.a);
        const bool street = s.kind == RoadKind::Street || s.kind == RoadKind::Collector;
        const bool highway = s.kind == RoadKind::Highway;
        const double r = street ? 0.0 : highway ? 1.6 : 0.8;
        const glm::dvec3 c = street ? glm::dvec3(0.25) : highway ? glm::dvec3(0.75, 0.4, 0.05) : glm::dvec3(0.08);
        for (double t = 0.0; t <= len; t += texel * 0.5) {
            const glm::dvec2 q = (s.a + (s.b - s.a) * (t / len) + half) / texel;
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx) {
                    const glm::ivec2 k(glm::floor(q + glm::dvec2(dx, dy) * r));
                    if (k.x >= 0 && k.y >= 0 && k.x < size && k.y < size) blend(k.x, k.y, c, 0.9);
                }
        }
    }
    const Railway& rail = plan.railway();                                                        
    for (std::size_t i = 0; i < rail.pts.size(); ++i) {
        const glm::dvec2 a = rail.pts[i], b = rail.pts[rail.next(i)];
        const glm::dvec3 c = rail.tunnel[i] ? glm::dvec3(0.6) : rail.bridge[i] ? glm::dvec3(0.9, 0.1, 0.8) : glm::dvec3(0.1, 0.2, 0.75);
        for (double t = 0.0; t <= 1.0; t += texel * 0.5 / rail.step)
            for (int d = -1; d <= 1; ++d) {
                const glm::ivec2 k(glm::floor((glm::mix(a, b, t) + half) / texel) + glm::dvec2(d, -d));
                if (k.x >= 0 && k.y >= 0 && k.x < size && k.y < size) blend(k.x, k.y, c, 0.95);
            }
    }
    for (const RailStation& st : rail.stations) {
        const glm::ivec2 c((rail.at(st.s) + half) / texel);
        for (int dy = -4; dy <= 4; ++dy)
            for (int dx = -4; dx <= 4; ++dx)
                if (c.x + dx >= 0 && c.y + dy >= 0 && c.x + dx < size && c.y + dy < size) blend(c.x + dx, c.y + dy, {1.0, 1.0, 1.0}, 1.0);
    }
    for (const Track& t : plan.tracks())
        for (std::size_t i = 1; i < t.pts.size(); ++i) {
            const double len = glm::length(t.pts[i] - t.pts[i - 1]);
            for (double s = 0.0; s <= len; s += texel * 0.5) {
                const glm::ivec2 k(glm::floor((t.pts[i - 1] + (t.pts[i] - t.pts[i - 1]) * (s / len) + half) / texel));
                if (k.x >= 0 && k.y >= 0 && k.x < size && k.y < size) blend(k.x, k.y, {0.45, 0.32, 0.18}, 0.9);
            }
        }
    return rgb;
}
}                   
