#include "gen/roof_plant.hpp"
#include "gen/distant_building.hpp"
#include "gen/interior.hpp"
#include "gen/forecourt.hpp"
#include "gen/stop_clearance.hpp"
#include "gen/workplace.hpp"
#include "mesh_checks.hpp"
#include "farm_details.hpp"
#include "dealer_details.hpp"
#include "gen/roof_plan.hpp"
#include "surface_audit.hpp"
#include "interior_draw.hpp"
#include "map_fuel.hpp"
#include "play.hpp"
#include "shared_plan.hpp"
#include "vertex_pack.hpp"

#include <doctest.h>
#include <chrono>
#include <set>
#include <string>
#include <thread>

using gen::BuildingType;

TEST_CASE("every glazed building type previews its furnished ground floor and preserves room IDs") {
    for (auto type:{BuildingType::Office,BuildingType::Loft,BuildingType::Civic,BuildingType::Villa,
                    BuildingType::Victorian,BuildingType::Flex,BuildingType::Warehouse,BuildingType::HighRise}) {
        CAPTURE(int(type));
        gen::Placement b;
        b.type=type;
        b.lot={{-18,-18},{18,18}};
        b.forward={.6f,.8f};
        b.centre={67,120};
        b.base=85.f;
        b.seed=43;
        // A distribution shed without an office only has steel loading doors.
        if (type==BuildingType::Warehouse)
            while (b.seed<90 && b.model().warehouse.annex.size().x<=0.f) ++b.seed;
        const auto model=b.model();
        b.footprint=gen::footprintOf(model);
        REQUIRE(gen::hasInterior(b));
        const glm::dvec3 origin{1000000,40,-1600000};
        const auto p=gen::interiorPlan(b,{origin.x,origin.z});
        REQUIRE(p);
        const auto& ground=p->floors.front();
        CHECK_FALSE(gen::interiorShell(*p,-1).mesh.empty());
        const bool tower=type==BuildingType::HighRise;
        vk::DrawUniforms u{};
        interiorOpenings(u,*p,origin,{},-1,.61f);
        CHECK(u.uOpeningCount==0);
        CHECK(u.uLobbyWindow.x==(tower ? float(b.seed&0xffffffu) : -1.f));
        CHECK(u.uLobbyWindow.y==.61f);
        const glm::vec2 f(u.uLobbyWindow.z,u.uLobbyWindow.w);
        CHECK(f==b.forward);
        std::set<unsigned> ids[2];
        for (auto lod:{0,1}) {
            std::vector<Vertex> v;
            MeshBuilder m(v);
            gen::generateBuilding(m,model,lod);
            bool bad=false;
            int panes=0;
            for (const auto& a:v) {
                if (lod && a.material==unsigned(Material::Glass)) ids[1].insert(a.windowId);
                if (a.material!=unsigned(Material::CarGlass)) continue;
                ++panes;
                ids[0].insert(a.windowId);
                if (a.pos.y<ground.base-.01f || a.pos.y>ground.top+.01f) bad=true;
                if (tower) continue;
                if (a.windowId<=1u || a.windowId>=gen::kWindowStrip) bad=true;
                const auto at=p->world(a.pos)-origin;
                const glm::vec2 d=glm::vec2(at.x,at.z)-glm::vec2(u.uLobbyBounds);
                if (std::abs(glm::dot(d,f))>u.uLobbyBounds.w+.76f ||
                    std::abs(glm::dot(d,glm::vec2(f.y,-f.x)))>u.uLobbyBounds.z+.76f) bad=true;
            }
            CHECK_FALSE(bad);
            CHECK((panes>0)==(lod==0));
            if (!lod) {
                const auto indexed=pack::indexedCell(v);
                CHECK(indexed.indices.size()-indexed.translucentOffset>=std::size_t(panes));
            }
        }
        if (!tower) for (auto id:ids[0]) CHECK(ids[1].contains(id));
    }
}

TEST_CASE("showrooms: measured bays keep both drive-outs and the counter aisle clear") {
    checkDealerDetails();
}

TEST_CASE("farm windows stay open between barn uprights and frame the right equipment") {
    checkFarmDetails();
}

TEST_CASE("closed outbuildings preview their contents without activating a walkable interior") {
    gen::Placement b;
    for (const auto type:{BuildingType::Barn,BuildingType::Shed}) {
        b.type=type;
        b.lot={{-12,-15},{12,15}};
        b.seed=15;
        if (type==BuildingType::Shed)
            while (b.seed<32 && b.model().shed.carport) ++b.seed;
        CHECK_FALSE(gen::hasInterior(b));
        CHECK_FALSE(gen::interiorPlan(b,{}));
        const auto view=gen::groundPlan(b,{});
        REQUIRE(view);
        const auto room=gen::interiorShell(*view,-1);
        CHECK(room.collision.boxes.empty());
        CHECK(room.mesh.size()>300);
        std::vector<Vertex> v;
        MeshBuilder m(v);
        gen::generateBuilding(m,b.model(),0);
        const auto glass=[](auto& vertex){ return vertex.material==unsigned(Material::CarGlass); };
        CHECK(std::count_if(v.begin(),v.end(),glass)>=6);
    }
    while (b.seed<120 && !b.model().shed.carport) ++b.seed;
    REQUIRE(b.model().shed.carport);
    CHECK_FALSE(gen::groundPlan(b,{}));
    b.type=BuildingType::Office;
    b.fuel=true;
    CHECK_FALSE(gen::hasInterior(b));
    b.fuel=false;
    b.showroom=town::Showroom::Motorcycles;
    CHECK_FALSE(gen::hasInterior(b));
}

TEST_CASE("street and motorway kiosks have a clear front window only at close detail") {
    gen::Placement station;
    station.fuel=true;
    for (bool service:{false,true}) for (int lod:{0,1,2}) {
        station.services=service;
        bool clear=false,wall=false;
        const auto middle=gen::pumpOrigin(station)+glm::vec3(-6.34f,1.67f,-15.17f);
        gen::forecourt(station,lod,[&](Surface s,glm::vec3 centre,glm::vec3 half,bool solid) {
            if (s.material==Material::CarGlass && glm::length(centre-middle)<.18f) clear=true;
            if (solid && glm::all(glm::lessThan(glm::abs(centre-middle),half))) wall=true;
        });
        CHECK(clear==(lod==0));
        CHECK(wall==(lod!=0));
    }
}

TEST_CASE("an ordinary street facade previews without activating interior physics") {
    const auto& plan=plan42();
    for (auto& plot:plan.plots()) {
        const auto cell=grid::cellAt(plot.centre.x,plot.centre.y);
        for (const auto& b:gen::planCell(plan,cell)) {
            if (b.type!=BuildingType::Office || !gen::hasInterior(b)) continue;
            const auto p=gen::interiorPlan(b,grid::cellOrigin(cell));
            REQUIRE(p);
            const auto eye=p->world(p->door+glm::vec3(0,1.65f,1.35f));
            Play play(plan,nullptr);
            Camera camera;
            play.spawn({eye.x,eye.z},std::atan2(-p->front.x,p->front.y));
            for (int i=0;i<6000 && !play.settled();++i) {
                play.update({}, {}, 1.f/60.f, camera);
                std::this_thread::sleep_for(std::chrono::milliseconds(2));
            }
            REQUIRE(play.settled());
            float visibility=0.f;
            const gen::InteriorPlan* preview=nullptr;
            for (int i=0;i<40;++i) preview=play.lobby(eye,1.f/60.f,visibility);
            REQUIRE(preview);
            CHECK(preview->seed==b.seed);
            CHECK(visibility==1.f);
            CHECK_FALSE(play.interior());
            CHECK_FALSE(play.insideBuilding());
            CHECK_FALSE(play.atLift());
            for (int i=0;i<30;++i) preview=play.lobby(eye+glm::dvec3(0,20,0),1.f/60.f,visibility);
            CHECK_FALSE(preview);
            CHECK(visibility==0.f);
            return;
        }
    }
    FAIL("No ordinary office generated");
}

TEST_CASE("fuel markers follow actual pumps across both map scales and viewport changes") {
    const auto& plan=plan42();
    town::MapFuel fuel;
    const auto verify=[&](glm::dvec2 at,double range,int expected) {
        const auto span=glm::dvec2(range);
        fuel.visible(plan,at,span);
        for (int i=0;i<6000 && !fuel.ready();++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
            fuel.visible(plan,at,span);
        }
        REQUIRE(fuel.ready());
        const auto& points=fuel.visible(plan,at,span);
        const auto count=std::count_if(points.begin(),points.end(),[&](auto p) { return glm::length(at-p)<.01; });
        CHECK(count==expected);
    };
    bool townStop=false;
    for (const auto& plot:plan.plots()) {
        if (townStop) break;
        if (plot.zone!=grid::Zone::Industrial && plot.zone!=grid::Zone::Office) continue;
        const auto cell=grid::cellAt(plot.centre.x,plot.centre.y);
        for (const auto& p:gen::planCell(plan,cell)) {
            if (!p.fuel || p.services) continue;
            const auto at=grid::cellOrigin(cell)+glm::dvec2(p.centre)+glm::dvec2(p.forward)*double(p.footprint.max.y-7.95f);
            verify(at,200.,1);
            verify(at,1000.,1);
            townStop=true;
            break;
        }
    }
    REQUIRE(townStop);
    int built=0,skipped=0;
    for (const auto& site:plan.stops()) {
        const auto c=grid::cellAt(site.centre.x,site.centre.y);
        const bool clear=gen::stopClear(plan,site,c);
        if (clear ? built : skipped) continue;
        const auto at=site.centre+site.front*12.05-glm::dvec2(site.front.y,-site.front.x)*32.;
        verify(at,200.,int(clear));
        if (clear) ++built;
        else ++skipped;
        if (built && skipped) break;
    }
    CHECK(built==1);
    CHECK(skipped==1);
}

TEST_CASE("industrial halls keep the same clear routes with active signs, rack labels and equipment") {
    using Solid=std::pair<glm::vec3,glm::vec3>;
    for (const auto type:{BuildingType::Warehouse,BuildingType::Flex}) {
        std::size_t extra=0;
        std::array<std::size_t,3> counts{};
        for (std::uint64_t seed=1;seed<=12;++seed) {
            CAPTURE(int(type)); CAPTURE(seed);
            gen::Placement b;
            b.type=type;
            b.seed=seed;
            b.forward={.6f,.8f};
            b.lot={{-16,-16},{16,16}};
            const auto model=b.model();
            b.footprint=gen::footprintOf(model);
            auto plan=gen::interiorPlan(b,{});
            REQUIRE(plan);
            REQUIRE(plan->hall);
            const auto& hall=*plan->hall;
            for (int lod=0;lod<3;++lod) {
                std::vector<Vertex> mesh;
                MeshBuilder m(mesh);
                gen::generateBuilding(m,model,lod);
                mesh_checks::checkValid(mesh,.5f);
                counts[lod]=std::max(counts[lod],mesh.size());
                const auto lit=std::count_if(mesh.begin(),mesh.end(),[](const auto& v){
                    return v.material==unsigned(Material::Lamp);
                });
                if (!lod) CHECK(lit>24);
            }
            const auto fittings=[&](int detail,std::vector<Solid>& solids) {
                std::vector<Vertex> v;
                MeshBuilder m(v);
                m.windowId=gen::kIndoorSurface;
                gen::buildHall(*plan,m,detail,[&](glm::vec3 a,glm::vec3 b,Surface,bool solid=true,bool=true) {
                    if (solid) solids.emplace_back(a,b);
                });
                return v;
            };
            std::vector<Solid> low,high;
            const auto preview=fittings(-1,low);
            const auto room=fittings(0,high);
            CHECK(low==high);
            mesh_checks::checkValid(room,.5f);
            REQUIRE(room.size()>preview.size());
            extra=std::max(extra,room.size()-preview.size());
            const int door=hall.officeFace<0 ? 0 : (hall.officeFace+2)%4;
            const auto f=footprintWalls(hall.bounds.min,hall.bounds.max,0)[door].frame;
            int blocked=0,lights=0,bad=0;
            for (const auto& v:room) {
                const auto d=v.pos-hall.opening;
                if (v.pos.y>.1f && v.pos.y<2.1f && std::abs(glm::dot(d,f.right))<.61f &&
                    std::abs(glm::dot(d,f.out))<.38f) ++blocked;
                lights+=v.material==unsigned(Material::Lamp);
                bad+=v.windowId!=gen::kIndoorSurface;
            }
            CHECK(blocked==0);
            CHECK(bad==0);
            CHECK(lights>24);
            plan->breaches.push_back({{hall.bounds.centre().x,1.96f,hall.bounds.min.y},0,3.8f,3.2f});
            high.clear();
            const auto wreck=fittings(0,high);
            CHECK(std::none_of(wreck.begin(),wreck.end(),[](const auto& v){
                return v.material==unsigned(Material::Lamp);
            }));
        }
        CHECK(extra<32000);
        CHECK(counts[0]>counts[1]);
        CHECK(counts[1]>counts[2]);
        MESSAGE(std::string(type==BuildingType::Warehouse ? "Warehouse" : "Flex")
                <<" peak near / middle / far "<<counts[0]<<" / "<<counts[1]<<" / "<<counts[2]
                <<", active fittings "<<extra);
    }
}

TEST_CASE("office roof fixtures have matching colliders and leave one uninterrupted deck underfoot") {
    using namespace gen::rooftop;
    std::array<int,6> kinds{};
    std::array<std::size_t,3> maxRoof{};
    int roofs=0;
    for (int i=0;i<42;++i) {
        CAPTURE(i);
        gen::Placement p;
        p.seed=rng::hash(42,i);
        p.type=i%3 ? BuildingType::Loft : BuildingType::Office;
        p.mediterranean=i%3==2;
        if (i%5==1) p.rowFloors=6;
        p.centre={128,128};
        const auto half=i%7 ? glm::vec2{11,10} : glm::vec2{6,6};
        p.lot={-half,half};
        const auto model=p.model();
        p.footprint=gen::footprintOf(model);
        const auto& office=model.office;
        const auto& f=office.facade;
        if (!gen::accessibleRoof(office)) continue;
        ++roofs;
        const auto plan=gen::interiorPlan(p,{});
        REQUIRE(plan);
        REQUIRE(plan->stairs);
        const auto stair=*plan->stairs;
        const auto h=gen::facadeHeight(f);
        const auto shell=gen::interiorShell(*plan,f.floors-1);
        layout(office.box,stair,h,p.seed,office.waterTank,f.frenchBalconies,
               [&](Fixture kind,gen::LocalBox b) {
            CAPTURE(int(kind));
            ++kinds[std::size_t(kind)];
            const auto c=(b.max+b.min)*.5f+glm::vec3(128,0,128),r=(b.max-b.min)*.5f;
            CHECK(std::any_of(shell.collision.boxes.begin(),shell.collision.boxes.end(),[&](const auto& box) {
                return glm::distance(box.centre,c)<.001f && glm::distance(box.half,r)<.001f;
            }));
            CHECK(b.min.x>office.box.min.x);
            CHECK(b.max.x<office.box.max.x);
            CHECK(b.min.z>office.box.min.y);
            CHECK(b.max.z<office.box.max.y);
            // The player can still walk a metre out from the stairs.
            if (b.min.z<stair.max.y+1.f && b.max.z>stair.min.y && b.min.y<h+2.1f)
                CHECK(std::abs(c.x-128.f-stair.centre().x)>r.x+.619f);
        });

        for (int lod=0;lod<3;++lod) {
            CAPTURE(lod);
            std::vector<Vertex> mesh,deck;
            MeshBuilder m(mesh);
            gen::generateBuilding(m,model,lod);
            float area=0;
            std::size_t count=0;
            const float top=lod==2 ? h+office.parapet : h;
            mesh_checks::forEachTriangle(mesh,[&](const auto& a,const auto& b,const auto& c) {
                if (a.pos.y>=h-.001f && b.pos.y>=h-.001f && c.pos.y>=h-.001f) count+=3;
                if (a.normal.y<.999f || std::abs(a.pos.y-top)>.002f) return;
                const auto centre=(a.pos+b.pos+c.pos)/3.f;
                const glm::vec2 xz(centre.x,centre.z);
                if (glm::any(glm::lessThan(xz,office.box.min)) || glm::any(glm::greaterThan(xz,office.box.max))) return;
                area+=mesh_checks::triArea(a,b,c);
                deck.insert(deck.end(),{a,b,c});
            });
            maxRoof[lod]=std::max(maxRoof[lod],count);
            const auto size=office.box.size();
            CHECK(area==doctest::Approx(size.x*size.y).epsilon(.0001));
            if (lod==2) {
                const auto code=deckPattern(office,office.box,stair);
                CHECK((code>>24)==0x6C);
                CHECK(deck.size()==6);
                for (const auto& v:deck) CHECK(v.windowId==code);
                std::vector<Vertex> far;
                MeshBuilder skyline(far);
                gen::addDistantBuilding(skyline,p,model);
                CHECK(std::count_if(far.begin(),far.end(),[&](const auto& v){return v.windowId==code;})==6);
            }
            const auto conflicts=surface_audit::inspect(deck);
            CHECK(conflicts.empty());
        }
    }
    for (auto n:kinds) CHECK(n>0);
    CHECK(roofs>=32);
    CHECK(maxRoof[0]>maxRoof[1]);
    CHECK(maxRoof[1]>maxRoof[2]);
    MESSAGE(roofs<<" office and loft roofs, peak vertices near / middle / far "
            <<maxRoof[0]<<" / "<<maxRoof[1]<<" / "<<maxRoof[2]);
}

TEST_CASE("office roof grille keeps its silhouette without hidden faces at middle detail") {
    std::vector<Vertex> v;
    MeshBuilder m(v);
    const glm::vec3 centre(17.6f,15.747f,11.572f);
    gen::rooftop::fan(m,centre,.682f,1);
    mesh_checks::checkValid(v);
    CHECK(v.size()==24);
    for (const auto& p:v) {
        CHECK(p.normal.y>.999f);
        CHECK(p.pos.y==doctest::Approx(centre.y+.045f));
        CHECK(glm::length(glm::vec2(p.pos.x-centre.x,p.pos.z-centre.z))<=.683f);
    }
}
