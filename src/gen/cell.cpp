#include "gen/trails.hpp"
#include "gen/boardwalk.hpp"
#include "gen/showroom.hpp"
#include "gen/patio.hpp"
#include "gen/cell.hpp"
#include "gen/city_meadow.hpp"
#include "gen/quarry_mesh.hpp"
#include "gen/street_shell.hpp"
#include "gen/ruins.hpp"
#include "gen/blast_facade.hpp"
#include "gen/mews_glass.hpp"
#include "gen/mews_detail.hpp"
#include "gen/parcel_alley.hpp"
#include "gen/forecourt.hpp"
#include "gen/foundation.hpp"
#include "gen/hillside.hpp"
#include "gen/front_walk.hpp"
#include "gen/greenway_kerbs.hpp"
#include "gen/armoury.hpp"
#include "gen/carport.hpp"
#include "gen/distant_building.hpp"
#include "gen/lake_surface.hpp"
#include "gen/river_stones.hpp"
#include "gen/river_surface.hpp"
#include "gen/harbour.hpp"
#include "gen/parking_lots.hpp"
#include "gen/airfield.hpp"
#include "gen/news.hpp"
#include "gen/railway.hpp"
#include "gen/city_ground.hpp"
#include "gen/field_mesh.hpp"
#include "gen/forest.hpp"
#include "gen/road_mesh.hpp"
#include "gen/metro_skyline.hpp"
#include "historic_quarter.hpp"
#include "gen/stone_house.hpp"
#include "gen/historic_end.hpp"
#include "parking_sites.hpp"
#include "gen/viaduct.hpp"
#include "gen/rural.hpp"
#include "gen/signs.hpp"
#include "gen/square.hpp"
#include "gen/terrain_mesh.hpp"
#include "gen/craters.hpp"
#include "gen/yard.hpp"
#include "noise.hpp"
#include "rng.hpp"
#include <algorithm>
#include <cmath>

namespace gen {
// Curving streets can put a corner stall farther from the sidewalk than
// the plot centre. Extend the paved apron just over the real outside edge.
FrontWalk carportApproach(FrontWalk w,glm::dvec2 base,const town::RoadView& streets) {
    const auto gate=base+glm::dvec2(w.at(1.f)),dir=glm::dvec2(w.front);
    double best=w.verge+2.8;
    for (const auto& ref:streets.roads) {
        const auto& road=*ref.road;
        // Road::layer only separates overlapping street paint by
        // millimetres. An ordinary sidewalk can have any layer.
        if (road.sidewalk<1. || road.grade || road.highwayRoute()) continue;
        for (std::size_t k=1;k<road.pts.size();++k) {
            const auto a=road.pts[k-1],v=road.pts[k]-a;
            const auto length=glm::length(v);
            if (length<.1) continue;
            const auto across=glm::dot(v,dir)/length;
            if (std::abs(across)>.35) continue;
            const double t=glm::dot(gate-a,v)/(length*length);
            if (t*length< -w.mouth || (t-1.)*length>w.mouth) continue;
            const auto d=a+v*t-gate;
            const auto distance=glm::length(d);
            if (distance<.1 || glm::dot(d,dir)<.90*distance) continue;
            const auto reach=(distance-road.halfCorridor())*distance/glm::dot(d,dir);
            const auto corner=std::abs(across)*w.mouth*distance/glm::dot(d,dir);
            best=std::min(best,reach+std::min(road.sidewalk-.22,.18+corner));
        }
    }
    if (best<w.verge+2.8) w.verge=std::max(w.verge,float(best));
    return w;
}

// A carport apron bridges from its level sill directly
// to the kerb. Following the cut terrain here can leave a
// wheel-deep trough between two independently raised slabs.
double carportHeight(const FrontWalk& w,const terrain::Island& land,glm::dvec2 world,
                     float along,double ground,float slab,int lod) {
    const auto depth=w.gate.y-w.start.y;
    if (w.verge<=0.f) return walkHeight(w,land,world,along,ground,slab,lod);
    const double remaining=w.gate.y+w.verge-along;
    const auto end=world+glm::dvec2(w.front)*remaining;
    const auto kerb=town::roadHeight(land,end)+.162+(lod ? .25 : 0.);
    return glm::mix(kerb,double(slab),std::clamp(remaining/(depth+w.verge),0.,1.));
}

std::vector<Vertex> generateCell(const town::Plan& plan, grid::CellCoord cell, int lod, const fire::Cell* damage,
                                 std::vector<cull::Building>* blocks, std::vector<glm::vec4>* lamps,
                                 std::vector<armoury::Site>* counters) {
    std::vector<Vertex> v;
    const CityGround city(plan, cell);
    TerrainSurface surface(v, terrainQuads(lod), grid::kCellSize);
    addCellTerrain(v, plan, cell, lod, &city, surface, damage);
    tintGroundCover(v, plan, cell);
    if (plan.showcase() == town::Showcase::None) markFieldBackdrop(v, plan, cell);
    if (const auto* site=plan.island().quarryNear(cell)) addQuarry(v,*site,grid::cellOrigin(cell),surface,lod);
    addLakeSurface(v, plan, grid::cellOrigin(cell), grid::kCellSize);
    addRiverSurface(v, plan.island().watershed(), grid::cellOrigin(cell), grid::kCellSize, lod <= 1);
    if (lod <= 1) addRiverStones(v, plan, cell);
    if (lod <= 1) addPondStones(v, plan, cell, lod);
    if (plan.showcase() == town::Showcase::None) addFields(v, plan, cell, lod, surface);
    const auto aprons=addFrontWalks(v, plan, cell, lod, surface, &city.roads());
    const auto paths=greenway::survey(plan,cell);
    paths.mesh(v,surface,lod,plan.metroPark(town::layoutAt(paths.origin+grid::kCellSize*.5)));
    greenway::approaches(v,plan.island(),surface,paths,lod);
    addTrails(v, plan, cell, lod, surface,paths);
    addBoardwalks(v,plan,cell,lod,surface);
    addTracks(v, plan, cell, lod, surface);
    addRoadBed(v, plan, cell, surface, city.roads());
    aprons.addStreets(v,plan,cell,lod);
    craterPaving(v,plan,cell,surface,damage);
    addViaducts(v, plan, cell, lod);
    addMonument(v, plan, cell, lod);
    addSquares(v, plan, cell, lod, false, lamps, damage);
    addAirfields(v, plan, cell, lod, &surface);
    addHarbours(v, plan, cell, lod);
    addParkingLots(v, plan, cell, lod);
    addRailway(v, plan, cell, lod);
    MeshBuilder m(v);
    paths.borders(m,plan,lod,nullptr,damage);
    addRuralFences(m, plan, cell, lod, nullptr, damage);
    if (plan.showcase() == town::Showcase::None) addCellFences(m, plan, cell, lod, nullptr, damage, &city.roads());
    addSigns(m, plan, cell, lod);
    addCellBuildings(v, plan, cell, lod, false, false, &surface, damage, blocks,counters);
    return v;
}
void addCellBuildings(std::vector<Vertex>& v, const town::Plan& plan, grid::CellCoord cell, int lod,
                      bool simplified, bool skylineOnly, const TerrainSurface* surface, const fire::Cell* damage,
                      std::vector<cull::Building>* blocks,std::vector<armoury::Site>* counters) {
    MeshBuilder m(v);
    auto placements = planCell(plan, cell);
    const std::size_t towers = std::ranges::count_if(placements,[](const auto& p) {
        return p.type==BuildingType::HighRise || p.facility==Facility::Headquarters;
    });
    stone::historic::StreetEnds ends;
    if (const auto limit=std::max<std::size_t>(skylineOnly ? 5 : 16,towers); simplified && placements.size()>limit) {
        const auto rank = [](const Placement& p) {
            const int priority = p.facility==Facility::Headquarters ? -1 : p.type == BuildingType::HighRise ? 0 : p.type == BuildingType::Warehouse ? 1 : 2;
            return std::pair(priority, rng::hash(p.seed, 0xD1574));
        };
        std::partial_sort(placements.begin(), placements.begin() + std::ptrdiff_t(limit), placements.end(),
                          [&](const Placement& a, const Placement& b) { return rank(a) < rank(b); });
        placements.resize(limit);
    }
    if (!simplified && lod<2) mews::draw(m,placements,surface,damage,plan.island().desert(),lod);
    auto bottoms=armoury::install(v,placements,cell,plan.island(),surface,simplified ? 2 : lod,counters);
    if (!simplified && lod<2 && surface) {
        for (const auto& p:placements) if (p.carport==Carport::Underground) {
            // The first excavation invalidates the draped terrain indices.
            if (bottoms.empty()) {
                bottoms.reserve(placements.size());
                for (const auto& b:placements) bottoms.push_back(foundationBottom(b,surface));
            }
            carport::Lane(p).cut(v);
        }
    }
    if (!simplified && lod<2) parcel::alley::across(m,placements,damage,plan.island().desert(),lod);
    for (const Placement& p : placements) {
        const std::size_t first = v.size();
        cull::Shell shell;
        const auto* burn=damage ? damage->find(p.seed) : nullptr;
        const bool ruin=burn && useRemains(p,*burn);
        if (ruin) drawRuin(m,p,*burn,lod);
        else if (p.dealership()) { drawShowroom(m,p,lod,damage); showroomRamp(m,p); }
        else if (p.fuel) drawForecourt(m, p, lod);
        else {
            auto building = p.model();
            if (blocks && !burn && !simplified) shell=streetShell(p,building);
            if (simplified) addDistantBuilding(m, p, building);
            else {
                if (plan.showcase() == town::Showcase::Industry) {
                    if (p.type==BuildingType::Warehouse) building.warehouse.cladding={Material::Brick,{.72f,.47f,.38f}};
                    if (p.type == BuildingType::Loft) building.office.shops = true;
                }
                // Upper tower windows normally sit on a single opaque
                // backing sheet. At close range use real openings when
                // a fire has removed glass without cutting the structure.
                if (!lod && p.type==BuildingType::HighRise && burn &&
                    std::any_of(burn->breaches.begin(),burn->breaches.end(),[](auto& b){return b.glassOnly;}))
                    building.highRise.tower.detailFloors=building.highRise.floors;
                generateBuilding(m, building, lod);
                if (!lod && building.office.historic) ends.draw(m,plan,cell,placements,p,building.office);
            }
            const float bottom=bottoms.empty() ? foundationBottom(p,surface) : bottoms[std::size_t(&p-placements.data())];
            foundation(m, p, building, lod, simplified, bottom-p.base);
        }
        if (burn && !ruin) { burnFacade(v,first,*burn); blastFacade(m,first,p,*burn,simplified ? 2 : lod,&plan.island(),grid::cellOrigin(cell)); }
        if (p.mewsStep && p.type==BuildingType::HighRise && !simplified && lod<2 && !ruin) {
            const auto& facing=placements[std::size_t(&p-placements.data()+p.mewsStep)];
            const auto* other=damage ? damage->find(facing.seed) : nullptr;
            if (!other || !other->ruined()) mews::lobbyReflection(std::span(v).subspan(first),p,facing);
        }
        const std::size_t end = v.size();
        if (!ruin && lod < 2 && !simplified) { drawApproach(m,p); stone::stoop(m,p,lod); }
        if (!ruin && p.patio.present() && !simplified) drawPatio(m,p,lod);
        if (!ruin && lod<2 && p.gatehouse() && !simplified) drawGatehouse(m,gatehouseBase(plan,cell,p),lod);
        for (std::size_t i = first; i < end; ++i) v[i].pos.y += p.base;
        placeBuilding(v,first,p);
        if (!simplified && p.carport!=Carport::None) carport::Lane(p).draw(m,lod);
        if (blocks) recordBuilding(*blocks,v,first,p,shell);
    }
}
}
