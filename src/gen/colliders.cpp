#include "gen/craters.hpp"
#include "gen/armoury.hpp"
#include "gen/carport.hpp"
#include "tree_fire.hpp"
#include "gen/showroom.hpp"
#include "gen/works.hpp"
#include "gen/front_walk.hpp"
#include "gen/greenway_kerbs.hpp"

#include "gen/square.hpp"
#include "gen/trails.hpp"
#include "gen/boardwalk.hpp"
#include "gen/airfield.hpp"
#include "gen/harbour.hpp"
#include "gen/news.hpp"
#include "gen/police_station.hpp"
#include "gen/office_roof.hpp"
#include "gen/tower_massing.hpp"
#include "gen/railway.hpp"

#include "gen/building.hpp"
#include "gen/cell.hpp"
#include "gen/city_meadow.hpp"
#include "gen/quarry_mesh.hpp"
#include "gen/parking.hpp"
#include "gen/parking_lots.hpp"
#include "gen/road_mesh.hpp"
#include "gen/field_mesh.hpp"
#include "gen/signs.hpp"
#include "gen/viaduct.hpp"
#include "gen/rural.hpp"
#include "gen/terrain_mesh.hpp"
#include "gen/vegetation.hpp"
#include "gen/yard.hpp"
#include "gen/patio.hpp"
#include "gen/forecourt.hpp"

#include <algorithm>
#include <cmath>

namespace gen {

namespace {

                                                                                          
ColliderBox placeBox(const Placement& p, glm::vec3 lo, glm::vec3 hi) {
    const glm::vec3 c = (lo + hi) * 0.5f;
    const glm::vec2 r(p.forward.y, -p.forward.x);
    const glm::vec2 xz = p.centre + r * c.x + p.forward * c.z;
    ColliderBox b;
    b.centre = {xz.x, p.base + c.y, xz.y};
    b.half = (hi - lo) * 0.5f;
    b.forward = p.forward;
    return b;
}

                                         
ColliderBox wallBox(const FencePanel& f) {
    const glm::vec3 d = f.b - f.a;
    const float len = glm::length(glm::vec2(d.x, d.z));
    ColliderBox b;
    b.centre = (f.a + f.b) * 0.5f + glm::vec3(0.0f, f.height * 0.5f - 0.2f, 0.0f);
    b.half = {f.width * 0.5f, f.height * 0.5f + 0.2f, len * 0.5f};
    b.forward = glm::vec2(d.x, d.z) / std::max(len, 1e-3f);
    return b;
}

}              

std::vector<ColliderBox> buildingBoxes(const Placement& p) {
    if (p.dealership()) {
        std::vector<ColliderBox> boxes;
        for (const auto& box:showroomBoxes(p)) boxes.push_back(placeBox(p,box.min,box.max));
        return boxes;
    }
    if (p.facility == Facility::Newsroom) return stationBoxes(p);
    if (p.fuel) {
        std::vector<ColliderBox> boxes;
        forecourt(p,1,[&](Surface,glm::vec3 c,glm::vec3 h,bool solid){
            if (!solid) return;
            auto low=c-h;
            if (boxes.empty()) low.y=p.footing-p.base;
            boxes.push_back(placeBox(p,low,c+h));
        });
        return boxes;
    }
    const BuildingParams params = p.model();
    if (p.facility==Facility::Headquarters) {
        const auto& b=p.footprint;
        const auto h=facadeHeight(params.office.facade);
        const auto slab=placeBox(p,{b.min.x,p.footing-p.base,b.min.y},{b.max.x,h,b.max.y});
        std::vector<ColliderBox> out{slab};
        for (auto part:station::roofFixtures(b,h,p.seed)) out.push_back(placeBox(p,part.min,part.max));
        const auto plan=interiorPlan(p,{});
        for (const auto& part:roofEntry(*plan->stairs,h,true))
            out.push_back(placeBox(p,part.bounds.min,part.bounds.max));
        for (float x:{b.min.x,b.max.x-.3f})
            out.push_back(placeBox(p,{x,h,b.min.y},{x+.3f,h+1.f,b.max.y}));
        for (float z:{b.min.y,b.max.y-.3f})
            out.push_back(placeBox(p,{b.min.x,h,z},{b.max.x,h+1.f,z+.3f}));
        return out;
    }
    if (p.type == BuildingType::HighRise) {
        std::vector<ColliderBox> out;
        const auto sections = highRiseSections(params.highRise);
        for (const auto& section : sections) {
            const float bottom = out.empty() ? p.footing - p.base : section.base;
            const float top = section.base + facadeHeight(section.facade);
            out.push_back(placeBox(p, {section.box.min.x, bottom, section.box.min.y},
                                  {section.box.max.x, top, section.box.max.y}));
        }
        const auto design=towers::style(params.highRise);
        towers::rear(design,sections.front(),params.highRise.front,[&](const towers::Wing& wing) {
            auto box=wing.bounds();
            box.min.y=p.footing-p.base;
            out.push_back(placeBox(p,box.min,box.max));
        });
        for (std::size_t i=1;i<sections.size();++i)
            towers::wings(design,sections[i],sections[i-1].box,[&](const towers::Wing& wing) {
                const auto box=wing.bounds();
                out.push_back(placeBox(p,box.min,box.max));
            });
        return out;
    }
    Footprint f = footprintOf(params);
    if (p.type == BuildingType::Victorian) f = params.victorian.box;
    if (p.type == BuildingType::Civic) f = params.civic.box;
    if (p.type == BuildingType::Villa) f = params.villa.box;
    float top = 3.0f;
    if (p.facility==Facility::PoliceOffice) top=facadeHeight(params.office.facade)+params.office.parapet;
    else if (p.desert) top = facadeHeight(params.villa.facade);
    else {
        std::vector<Vertex> v;
        MeshBuilder m(v);
        generateBuilding(m, params, 2);
        for (const Vertex& x : v) top = std::max(top, x.pos.y);
    }

    const float footing = p.footing - p.base;                                                 
    std::vector<ColliderBox> out{placeBox(p, {f.min.x, footing, f.min.y}, {f.max.x, top, f.max.y})};
    if (p.type == BuildingType::Victorian)
        for (LocalBox b : porchBoxes(params.victorian)) {
            if (b.min.y <= 0.0f) b.min.y = footing;                                        
            out.push_back(placeBox(p, b.min, b.max));
        }
    if (p.type == BuildingType::Shed && params.shed.carport) {                           
        out.clear();
        for (const LocalBox& b : carportBoxes(params.shed)) out.push_back(placeBox(p, b.min, b.max));
    }
    if (p.type == BuildingType::Villa)
        for (auto b : villaBoxes(params.villa)) {
            if (b.min.y<=0.f) b.min.y=footing;
            out.push_back(placeBox(p,b.min,b.max));
        }
    if (p.type == BuildingType::Civic)
        for (LocalBox b : civicBoxes(params.civic)) {
            if (b.min.y <= 0.0f) b.min.y = footing;
            out.push_back(placeBox(p, b.min, b.max));
        }
    return out;
}

bool plantPost(Model m, float& radius, float& height) {
    if (m <= Model::LiveOakB || (m >= Model::PineA && m <= Model::PineC)) radius = 0.3f, height = 3.0f;
    else if (m>=Model::SilverBirch && m<=Model::Cypress) {
        radius=m==Model::Cypress || m==Model::SilverBirch || m==Model::Poplar ? .18f : .29f;
        height=m==Model::Poplar || m==Model::SilverBirch ? 4.f : 3.f;
    }
    else if (m == Model::Ficus) radius = .46f, height = 3.0f;
    else if (m == Model::GrandHardwood || m == Model::GrandPine) radius = .72f, height = 7.f;
    else if (m >= Model::PalmA && m <= Model::PalmC) radius = 0.2f, height = 4.0f;
    else if (m >= Model::BushA && m <= Model::AzaleaB) radius = 0.55f, height = 0.9f;
    else if (m == Model::PalmettoA || m == Model::PalmettoB) radius=.62f, height=1.16f;
    else if (m == Model::Cactus) radius=.20f, height=3.54f;
    else if (m == Model::Hydrant || m == Model::Mailbox) radius = .16f, height = 1.15f;
    else if (m == Model::Cabinet || m == Model::Bin) radius = .38f, height = 1.25f;
    else if (m == Model::Lantern) radius=.10f, height=4.76f;
    else if (m == Model::Transit || m == Model::Chevron) radius=.12f, height=2.f;
    else if (m == Model::Planter) radius = .27f, height = .7f;
    else return false;
    return true;
}

std::vector<fire::Trunk> treeTrunks(const Instances& plants) {
    std::vector<fire::Trunk> roots;
    for (const auto& g:plants.groups) {
        float r=0,h=0;
        if (!hasImpostor(g.model) || !plantPost(g.model,r,h)) continue;
        const float crown=fire::kDenseCrownFraction*crownRadius(g.model),top=1.f/matureScale(g.model,1.f);
        for (auto i=g.first;i<g.first+g.count;++i) {
            const auto& t=plants.data[i];
            roots.push_back({t.pos,r*t.scale,h*t.scale,crown*t.scale,top*t.scale});
        }
    }
    return roots;
}

static fire::Trunk bushFuel(const ColliderPost& bush) {
    return {bush.base,bush.radius,0.f,fire::kDenseCrownFraction*bush.radius,bush.height};
}

void addShrubs(std::vector<fire::Trunk>& roots,const std::vector<ColliderPost>& shrubs) {
    roots.reserve(roots.size()+shrubs.size());
    for (const auto& bush:shrubs) roots.push_back(bushFuel(bush));
}

std::vector<fire::Trunk> fireRoots(const Instances& plants) {
    auto roots=treeTrunks(plants);
    for (const auto& g:plants.groups) {
        float r=0,h=0;
        if (!softPlant(g.model) || !plantPost(g.model,r,h)) continue;
        for (auto i=g.first;i<g.first+g.count;++i) {
            const auto& t=plants.data[i];
            roots.push_back(bushFuel({t.pos,r*t.scale,h*t.scale}));
        }
    }
    return roots;
}

std::vector<glm::vec3> collisionSurface(const town::Plan& plan,grid::CellCoord cell,
                                        const std::vector<Placement>& buildings) {
    return collisionSurface(plan,cell,buildings,nullptr);
}

std::vector<glm::vec3> collisionSurface(const town::Plan& plan,grid::CellCoord cell,
                                        const std::vector<Placement>& buildings,const fire::Cell* damage) {
    std::vector<glm::vec3> triangles;
    std::vector<Vertex> v;
    TerrainSurface surface(v,terrainQuads(0),grid::kCellSize);
    addCellTerrain(v,plan,cell,0,nullptr,surface,damage);
    if (const auto* site=plan.island().quarryNear(cell)) addQuarry(v,*site,grid::cellOrigin(cell),surface,0,true);
    addTracks(v,plan,cell,0,surface);
    addBoardwalks(v,plan,cell,0,surface,true);
    addRoads(v, plan, cell, 0, false);
    craterPaving(v,plan,cell,surface,damage);
    addViaductColliders(v,plan,cell);
    addMonument(v, plan, cell, 0);
    addSquares(v, plan, cell, 0, true);
    addRailway(v, plan, cell, 0, true);
    addGarageRamps(v,plan,cell,surface,buildings);
    greenway::approaches(v,plan.island(),surface,greenway::survey(plan,cell),0,true);
    for (const auto& p:buildings) if (armoury::fits(p)) armoury::cut(v,p);
    for (const auto& p:buildings)
        if (p.carport==Carport::Underground) carport::Lane(p).cut(v);
    MeshBuilder surfaceBuilder(v);
    for (const auto& p:buildings)
        if (p.carport!=Carport::None) carport::Lane(p).surface(surfaceBuilder);
    triangles.reserve(v.size());
    for (const Vertex& x : v) triangles.push_back(x.pos);
    for(const auto& b:buildings) if(b.services || b.dealership()) {
        v.clear();
        MeshBuilder m(v);
        if (b.dealership()) showroomRamp(m,b);
        else stopEntrances(m,b);
        for(const auto& vertex:v) {
            const auto q=vertex.pos;
            const auto xz=b.centre+b.forward*q.z+glm::vec2(b.forward.y,-b.forward.x)*q.x;
            triangles.emplace_back(xz.x,b.base+q.y,xz.y);
        }
    }
    return triangles;
}

CellColliders cellColliders(const town::Plan& plan, grid::CellCoord cell) {
    CellColliders c;
    c.cell = cell;
    c.buildings = planCell(plan, cell);
    const auto& buildings = c.buildings;
    c.triangles=collisionSurface(plan,cell,buildings);
    std::vector<ColliderBox> porches;                                               
    for (const Placement& p : buildings) {
        const std::vector<ColliderBox> b = buildingBoxes(p);
        c.boxes.push_back(b[0]);
        for (std::size_t i = 1; i < b.size(); ++i)
            (p.type == BuildingType::HighRise ? c.towerSections : c.extras).emplace_back(c.boxes.size()-1,buildings.size()+porches.size()+i-1);
        porches.insert(porches.end(), b.begin() + 1, b.end());
    }
    c.boxes.insert(c.boxes.end(), porches.begin(), porches.end());
    for (const auto& p : buildings)
        for (int i = 0; i < p.entry.count; ++i) {
            const auto b = p.entry.step(i);
            c.extras.emplace_back(&p-buildings.data(),c.boxes.size());
            c.boxes.push_back(placeBox(p,b.min,b.max));
            // Tall exterior flights can trap the capsule between two
            // consecutive risers. Ease each nosing by half a rise over
            // the front third of the next tread. Keep the next lip
            // within the player's 35 cm step clearance.
            if (p.entry.count>=8 && p.entry.rise>.17f && 1.5f*p.entry.rise<.345f && i+1<p.entry.count) {
                c.extras.emplace_back(&p-buildings.data(),c.boxes.size());
                c.boxes.push_back(placeBox(p,{b.min.x,b.min.y,b.max.z},
                                             {b.max.x,b.max.y-p.entry.rise*.5f,b.max.z+.11f}));
            }
        }
    for (const auto& p : buildings) if (p.patio.present())
        for (const auto& b : patioBoxes(p)) {
            c.extras.emplace_back(&p-buildings.data(),c.boxes.size());
            c.boxes.push_back(placeBox(p,b.min,b.max));
        }
    for (const auto& p : buildings) if (p.gatehouse()) {
        c.extras.emplace_back(&p-buildings.data(),c.boxes.size());
        auto base=gatehouseBase(plan,cell,p);
        base.y-=p.base;
        c.boxes.push_back(placeBox(p,base-glm::vec3(1.2f,.45f,1.35f),base+glm::vec3(1.2f,2.77f,1.35f)));
    }
    // These are independent underground solids. Opening the apartment
    // above must not remove the stair under the player.
    for (const auto& p:buildings) if (armoury::fits(p))
        armoury::collide(c.boxes,armoury::survey(p,cell,plan.island()));
    for (const auto& p:buildings) if (p.carport!=Carport::None) carport::Lane(p).collide(c.boxes);
    airfieldBoxes(c.boxes, plan, cell);
    harbourColliders(c, plan);
    parkingColliders(c, plan);
    const auto origin = grid::cellOrigin(cell);
    for (const SignSpot& sign : signSpots(plan, cell)) {
        const auto at = glm::vec2(sign.pos - origin);
        const float bottom = sign.postBottom(), top = sign.postTop();
        c.boxes.push_back({{at.x, (bottom + top) * 0.5f, at.y},
                           {kSignPostHalfWidth, (top - bottom) * 0.5f, kSignPostHalfWidth}});
    }
    c.cars = parkCars(plan, cell, buildings);

                                                                             
    std::vector<FencePanel> panels;
    std::vector<Vertex> v;
    MeshBuilder m(v);
    addRuralFences(m, plan, cell, 1, &panels);
    addCellFences(m, plan, cell, 1, &panels);
    greenway::survey(plan,cell).borders(m,plan,1,&panels);
    for (const auto& field : plan.airfields()) airfieldFence(m,field,cell,1,&panels);
    for (const FencePanel& f : panels)
        if (f.style==FenceStyle::Hedge) c.hedges.push_back(f);
        else if (f.solid) c.boxes.push_back(wallBox(f));
        else c.panels.push_back(f);

    const Instances plants=collisionPlants(plan,cell);
    c.trees=treeTrunks(plants);
    std::erase_if(c.cars, [&](const Plant& car) {                                         
        for (const InstanceGroup& g : plants.groups)
            if (g.model == car.model)
                for (std::uint32_t i = g.first; i < g.first + g.count; ++i)
                    if (plants.data[i].pos == car.pos) return false;
        return true;
    });
    for (const InstanceGroup& g : plants.groups) {
        if (g.model >= Model::Pallet && g.model <= Model::Timber) {
            constexpr glm::vec3 sizes[] = {{.6f,.21f,.5f},{.6f,.46f,.28f},{1.73f,.66f,.51f},
                                           {1.05f,.36f,.42f},{1.35f,.48f,.73f}};
            const auto half = sizes[int(g.model)-int(Model::Pallet)];
            for (std::uint32_t i = g.first; i < g.first+g.count; ++i) {
                const auto& in = plants.data[i];
                c.boxes.push_back({in.pos+glm::vec3(0,half.y,0),half,{std::sin(in.yaw),std::cos(in.yaw)}});
            }
        }
        if (g.model == Model::Bench)
            for (std::uint32_t i = g.first; i < g.first + g.count; ++i) {
                const Instance& in = plants.data[i];
                c.boxes.push_back({in.pos + glm::vec3(0.0f, 0.45f, 0.0f), {0.95f, 0.45f, 0.3f},
                                   {std::sin(in.yaw), std::cos(in.yaw)}});
            }
        float radius = 0.0f, height = 0.0f;
        if (!plantPost(g.model, radius, height)) continue;
        // The narrow solid stem reaches the visible tip. Keep the leafy
        // volume separate so crossing the outer crown only loads a rotor.
        const bool tree=hasImpostor(g.model);
        if (tree) height=1.f/matureScale(g.model,1.f);
        for (std::uint32_t i = g.first; i < g.first + g.count; ++i) {
            const Instance& in = plants.data[i];
            (softPlant(g.model) ? c.bushes : c.posts).push_back({in.pos, radius * in.scale, height * in.scale + (tree ? .2f : 0.f)});
        }
    }
    return c;
}

}                  
