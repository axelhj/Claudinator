#include "gen/blast_facade.hpp"
#include "gen/cell.hpp"
#include "gen/foundation.hpp"
#include "gen/ruins.hpp"
#include "gen/showroom.hpp"
#include "interior_draw.hpp"
#include "mesh_checks.hpp"
#include "shared_plan.hpp"

#include <doctest.h>
#include <algorithm>
#include <map>

namespace {

using Type=gen::BuildingType;

gen::Placement placement(Type type) {
    gen::Placement p;
    p.type=type;
    p.seed=42;
    p.lot={{-22,-18},{22,18}};
    p.footprint=gen::footprintOf(p.model());
    return p;
}

fire::Structure damage(const gen::Placement& p,const fire::Breach& b) {
    fire::Structure s;
    s.seed=p.seed;
    s.steel=true;
    s.industrial=p.type==Type::Warehouse || p.type==Type::Flex;
    s.stage=fire::Stage::Scorched;
    s.hit=b.hit;
    s.bottom=b.bottom;
    s.top=b.top;
    s.radius=b.radius;
    s.breaches.push_back(b);
    return s;
}

// Segment through the glass and the backing mesh in either direction.
bool blocked(const std::vector<Vertex>& v,glm::vec3 at,glm::vec3 normal={0,0,1}) {
    for (std::size_t i=0;i+2<v.size();i+=3) {
        const auto a=v[i].pos;
        const auto e=v[i+1].pos-a,f=v[i+2].pos-a;
        const auto p=glm::cross(normal,f);
        const float det=glm::dot(e,p);
        if (std::abs(det)<1.e-7f) continue;
        const auto q=glm::cross(at-a,e);
        const float u=glm::dot(at-a,p)/det,w=glm::dot(normal,q)/det;
        if (u>=0 && w>=0 && u+w<=1 && std::abs(glm::dot(f,q)/det)<.62f) return true;
    }
    return false;
}

bool same(const Vertex& a,const Vertex& b) {
    return a.pos==b.pos && a.uv==b.uv && a.normal==b.normal && a.color==b.color &&
           a.material==b.material && a.windowId==b.windowId;
}

// The generated building already has smooth normals on curved decoration.
// Only the untouched original triangles are compacted ahead of the cut
// pieces. Check every new triangle against its flat geometric normal.
void checkCuts(const std::vector<Vertex>& before,const std::vector<Vertex>& after) {
    auto original=before.begin();
    auto cut=after.begin();
    while (cut!=after.end()) {
        while (original!=before.end() && !std::equal(cut,cut+3,original,same)) original+=3;
        if (original==before.end()) break;
        original+=3;
        cut+=3;
    }
    mesh_checks::checkValid({cut,after.end()});
}

// A low-detail pane can span multiple storeys. Clipping adds vertices
// but should preserve the glazed area outside the struck storey per ID.
std::map<unsigned,double> glassArea(const std::vector<Vertex>& v,const gen::InteriorFloor& floor) {
    std::map<unsigned,double> area;
    mesh_checks::forEachTriangle(v,[&](auto& a,auto& b,auto& c) {
        if (a.material!=unsigned(Material::Glass) && a.material!=unsigned(Material::CarGlass)) return;
        std::array<double,3> h{a.pos.y,b.pos.y,c.pos.y};
        std::sort(h.begin(),h.end());
        const auto [low,mid,high]=h;
        const auto below=[&](double y) {
            if (y<=low) return 0.;
            if (y>=high) return 1.;
            if (y<mid) return (y-low)*(y-low)/((mid-low)*(high-low));
            return 1.-(high-y)*(high-y)/((high-mid)*(high-low));
        };
        const double outside=below(floor.base-.001)+1.-below(floor.top+.001);
        if (outside>1.e-7) area[a.windowId]+=outside*mesh_checks::triArea(a,b,c);
    });
    return area;
}

}

TEST_CASE("a blast clips broad wall triangles with continuous texture coordinates and no cell leakage") {
    std::vector<Vertex> v;
    MeshBuilder m(v);
    m.face(Frame{},{{-8,0},{8,10}});
    const auto previous=v;
    m.surface={Material::Glass};
    m.windowId=12345;
    m.face(Frame{},{{-20,0},{20,14}});
    const fire::Breach b{{1,7,0},5,9,4.f};
    const auto hit=damage(placement(Type::Office),b);
    gen::burnFacade(v,previous.size(),hit);
    gen::blast::Cutter cut;
    cut.cut(v,previous.size(),b);
    CHECK(std::equal(previous.begin(),previous.end(),v.begin(),same));
    v.erase(v.begin(),v.begin()+std::ptrdiff_t(previous.size()));
    mesh_checks::checkValid(v);
    for (const auto& a:v) {
        CHECK(a.material==unsigned(Material::Glass));
        CHECK(a.windowId==12345);
        CHECK(a.pos.z==0.f);
        CHECK(a.color==glm::vec3(1.f));
        CHECK(glm::length(a.uv-glm::vec2(a.pos))<1.e-4f);
    }
    CHECK_FALSE(blocked(v,b.hit));
    CHECK(blocked(v,{1,4.7f,0}));
    CHECK(blocked(v,{1,9.3f,0}));
    CHECK(blocked(v,{-3.1f,7,0}));
    CHECK(blocked(v,{5.1f,7,0}));
    float area=0;
    mesh_checks::forEachTriangle(v,[&](auto& a,auto& b,auto& c){area+=mesh_checks::triArea(a,b,c);});
    CHECK(area==doctest::Approx(40.f*14.f-8.f*4.f));
}

TEST_CASE("blasted steel facades retain the other levels and expose the same opening across LODs") {
    for (auto type:{Type::Office,Type::Loft,Type::HighRise,Type::Civic}) {
        const auto p=placement(type);
        const auto plan=gen::interiorPlan(p,{});
        REQUIRE(plan);
        const auto& floor=plan->floors[plan->floors.size()/2];
        const auto& box=floor.bounds;
        const glm::vec3 at(box.centre().x+.17f,(floor.base+floor.top)*.5f,box.max.y);
        const float radius=std::min(5.5f,box.size().x*.35f);
        const auto hit=damage(p,{at,floor.base,floor.top,radius});
        for (int lod:{0,1,2}) {
            CAPTURE(int(type)); CAPTURE(lod);
            std::vector<Vertex> v;
            MeshBuilder m(v);
            gen::generateBuilding(m,p.model(),lod);
            const auto peak=[&] {
                float y=0;
                for (const auto& a:v) y=std::max(y,a.pos.y);
                return y;
            };
            const auto intact=glassArea(v,floor);
            const auto height=peak();
            CHECK(blocked(v,at));
            gen::burnFacade(v,0,hit);
            const auto uncut=v;
            gen::blastFacade(m,0,p,hit,lod);
            checkCuts(uncut,v);
            CHECK_FALSE(blocked(v,at));
            CHECK(blocked(v,{box.min.x+.21f,at.y,at.z}));
            CHECK(blocked(v,{at.x,at.y,box.min.y}));
            CHECK(peak()==height);
            const auto glazing=glassArea(v,floor);
            CHECK(std::equal(glazing.begin(),glazing.end(),intact.begin(),intact.end(),[](auto& a,auto& b) {
                return a.first==b.first && std::abs(a.second-b.second)<.0002*std::max(1.,b.second);
            }));
            int posts=0,slabs=0;
            for (const auto& a:v) {
                if (std::abs(a.pos.x-at.x)>=radius+.25f || std::abs(a.pos.z-at.z)>.55f) continue;
                if (a.material==unsigned(Material::Aluminum) && std::abs(a.pos.y-floor.base)<.06f) ++posts;
                if (a.material==unsigned(Material::Concrete) && std::abs(a.pos.y-floor.top)<.26f && a.color.r<.3f) ++slabs;
            }
            CHECK(posts>0);
            CHECK(slabs>0);
        }
    }
}

TEST_CASE("industrial holes have crumpled dark cladding and lighter torn edges") {
    for (auto type:{Type::Warehouse,Type::Flex}) {
        const auto p=placement(type);
        const auto plan=gen::interiorPlan(p,{});
        REQUIRE(plan);
        REQUIRE(plan->hall);
        const auto& hall=*plan->hall;
        const glm::vec3 at(hall.bounds.centre().x,1.96f,hall.bounds.min.y);
        const auto hit=damage(p,{at,0,3.8f,std::min(6.f,hall.bounds.size().x*.34f)});
        int near=0;
        for (int lod:{0,1}) {
            CAPTURE(int(type)); CAPTURE(lod);
            std::vector<Vertex> v;
            MeshBuilder m(v);
            gen::generateBuilding(m,p.model(),lod);
            CHECK(blocked(v,at));
            gen::burnFacade(v,0,hit);
            const auto uncut=v;
            gen::blastFacade(m,0,p,hit,lod);
            checkCuts(uncut,v);
            CHECK_FALSE(blocked(v,at));
            CHECK(blocked(v,at+glm::vec3(0,3.f,0)));
            int folds=0;
            for (auto& a:v)
                if (a.material==unsigned(Material::CorrugatedSteel) && a.color.r<.3f &&
                    a.pos.z<hall.bounds.min.y-.02f && std::abs(a.normal.x)>.05f) ++folds;
            CHECK(folds>=12);
            if (!lod) near=folds;
            else CHECK(folds<near);
        }
    }
}

TEST_CASE("streamed storeys retain inward faces and slabs until the real room replaces them") {
    for (auto type:{Type::Office,Type::HighRise,Type::Warehouse,Type::Flex}) {
        CAPTURE(int(type));
        const auto p=placement(type);
        auto plan=gen::interiorPlan(p,{});
        REQUIRE(plan);
        const auto& floor=plan->floors[plan->floors.size()/2];
        const auto box=plan->hall ? plan->hall->bounds : floor.bounds;
        const float base=plan->hall ? 0.f : floor.base;
        const float top=plan->hall ? plan->hall->height : floor.top;
        const glm::vec3 at(box.centre().x,(base+top)*.5f,box.max.y);
        const glm::vec3 back(at.x,at.y,box.min.y);
        auto hit=damage(p,{at,base,top,box.size().y*.28f});
        for (int n=1;n<=2;++n) {
            if (n==2) hit.breaches.push_back({back,base,top,box.size().y*.28f});
            plan->breaches=hit.breaches;
            vk::DrawUniforms u{};
            interiorOpenings(u,*plan,{}, {},0,1.f);
            const float id=u.uLobbyWindow.x>=0 ? u.uLobbyWindow.x : -1.f-u.uLobbyWindow.x;
            CHECK(id==float(p.seed&0xffffffu));
            std::vector<Vertex> v;
            MeshBuilder m(v);
            gen::blastFacade(m,0,p,hit,1);
            std::vector<Vertex> inside;
            for (const auto& a:v) if (a.windowId==(0x56000000u | unsigned(id)) &&
                (a.normal.z>.99f || std::abs(a.normal.y)>.99f)) inside.push_back(a);
            mesh_checks::checkValid(inside);
            CHECK(blocked(inside,back)==(n==1));
            const auto c=box.centre();
            CHECK(blocked(inside,{c.x,base,c.y},{0,1,0}));
            CHECK(blocked(inside,{c.x,top,c.y},{0,1,0}));
        }
    }
}

TEST_CASE("overlapping holes share one opening and non-steel and unstruck buildings stay unchanged") {
    const auto p=placement(Type::Office);
    const auto plan=gen::interiorPlan(p,{});
    REQUIRE(plan);
    const auto& floor=plan->floors.front();
    const float z=floor.bounds.max.y;
    auto s=damage(p,{{-3,2,z},0,floor.top,5.f});
    s.breaches.push_back({{4,2,z},0,floor.top,5.f});
    std::vector<gen::blast::Opening> edges;
    for (const auto& b:s.breaches) gen::blast::exposures(edges,floor.bounds,0,floor.top,b);
    REQUIRE(edges.size()==1);
    CHECK(edges.front().hi-edges.front().lo==doctest::Approx(17.f));
    auto destroyed=*plan;
    destroyed.breaches=s.breaches;
    int count=0;
    gen::blast::supports(destroyed,0,[&](auto lo,auto hi) {
        CHECK(glm::all(glm::greaterThan(hi,lo)));
        CHECK(std::abs((hi.x+lo.x)*.5f)>1.f);
        CHECK(hi.z<z);
        ++count;
    });
    CHECK(count==4);
    std::vector<Vertex> v;
    MeshBuilder m(v);
    gen::generateBuilding(m,p.model(),1);
    const auto intact=v;
    auto noBlast=s;
    noBlast.breaches.clear();
    gen::blastFacade(m,0,p,noBlast,1);
    s.steel=false;
    gen::blastFacade(m,0,p,s,1);
    CHECK(std::equal(intact.begin(),intact.end(),v.begin(),v.end(),same));
    s.steel=true;
    gen::blastFacade(m,0,p,s,1);
    mesh_checks::checkValid(v);
    CHECK_FALSE(blocked(v,{0,2,z}));
    auto copy=intact;
    MeshBuilder other(copy);
    gen::blastFacade(other,0,p,s,1);
    CHECK(std::equal(v.begin(),v.end(),copy.begin(),copy.end(),same));
}

TEST_CASE("damaged showroom walls retain the drive-in entrance") {
    auto p=placement(Type::Office);
    p.showroom=town::Showroom::Motorcycles;
    p.footprint={{-gen::kShowHalf,-6},{gen::kShowHalf,6}};
    const auto hit=damage(p,{{4,2,6},0,gen::kShowHeight,10.f});
    std::vector<Vertex> v;
    MeshBuilder m(v);
    gen::drawShowroom(m,p,0,nullptr);
    gen::burnFacade(v,0,hit);
    gen::blastFacade(m,0,p,hit,0);
    mesh_checks::checkValid(v);
    CHECK_FALSE(blocked(v,{0,1.9f,6}));
    CHECK_FALSE(blocked(v,{3.4f,1.9f,6}));
    CHECK(blocked(v,{-8.6f,1.9f,6}));
}

TEST_CASE("a steel strike generated in a streamed cell uses the building origin, rotation and slab height") {
    const auto& plan=plan42();
    for (const auto& plot:plan.plots()) {
        const auto c=grid::cellAt(plot.centre.x,plot.centre.y);
        for (const auto& p:gen::planCell(plan,c)) {
            if (p.type!=Type::Office || p.fuel || p.dealership()) continue;
            const auto room=gen::interiorPlan(p,{});
            if (!room || room->floors.size()<2) continue;
            const auto& f=room->floors[1];
            const glm::vec3 hit(f.bounds.centre().x+.19f,(f.base+f.top)*.5f,f.bounds.max.y);
            const glm::vec3 at(room->world(hit)),normal(p.forward.x,0,p.forward.y);
            fire::Cell cell;
            cell.coord=c;
            cell.buildings.push_back(damage(p,{hit,f.base,f.top,6.2f}));
            std::vector<Vertex> before,after;
            gen::addCellBuildings(before,plan,c,1);
            gen::addCellBuildings(after,plan,c,1,false,false,nullptr,&cell);
            CHECK(blocked(before,at,normal));
            CHECK_FALSE(blocked(after,at,normal));
            return;
        }
    }
    FAIL("No ordinary multi-storey office");
}

TEST_CASE("damaged tower decks keep the same exposed finish through streaming and room selection") {
    auto p=placement(Type::HighRise);
    p.lot={{-16,-15},{16,15}};
    p.seed=43;
    p.footprint=gen::footprintOf(p.model());
    auto room=gen::interiorPlan(p,{});
    REQUIRE(room);
    REQUIRE(room->floors.size()>9);
    auto strike=[&](int i) {
        const auto& f=room->floors[i];
        return fire::Breach{{f.bounds.centre().x,f.base+1.6f,f.bounds.max.y},f.base,f.top,4.f};
    };
    auto s=damage(p,strike(0));
    for (int i:{7,8}) s.breaches.push_back(strike(i));
    room->breaches=s.breaches;
    const auto tag=0x56000000u|unsigned(p.seed);
    const auto check=[&](const std::vector<Vertex>& mesh,unsigned id) {
        for (int level:{0,7,8}) {
            const auto& f=room->floors[level];
            const float floor=level ? f.base : std::max(.006f,room->door.y);
            int above=0,below=0,back=0;
            for (const auto& v:mesh) {
                if (v.windowId!=id) continue;
                if (v.normal.z>.99f && std::abs(v.pos.z-f.bounds.min.y)<.3f &&
                    v.pos.y>=f.base && v.pos.y<f.top-.1f && v.color==gen::blast::charred.tint) ++back;
                const bool up=v.normal.y>.99f && std::abs(v.pos.y-floor)<.001f;
                const bool down=v.normal.y<-.99f && std::abs(v.pos.y-f.top+.16f)<.001f;
                if (!up && !down) continue;
                if (up) ++above;
                else ++below;
                REQUIRE(v.material==unsigned(Material::Concrete));
                REQUIRE(v.color==(up ? gen::blast::scorchedDeck : gen::blast::charred).tint);
                REQUIRE(glm::distance(v.uv,glm::vec2(v.pos.x,-v.normal.y*v.pos.z))<.001f);
            }
            CHECK(above>0);
            CHECK(below>0);
            CHECK(back>0);
        }
    };
    for (const int lod:{0,1,2}) {
        std::vector<Vertex> mesh;
        MeshBuilder m(mesh);
        gen::foundation(m,p,p.model(),lod,false,-.7f);
        gen::blastFacade(m,0,p,s,lod);
        check(mesh,tag);
        for (const auto& v:mesh) if (v.windowId==tag && v.normal.y>.99f) CHECK(v.pos.y>.005f);
    }
    for (const int detail:{-1,8}) {
        const auto shell=gen::interiorShell(*room,detail);
        check(shell.mesh,0u);
        // The unstruck top of the shared slab retains its indoor finish.
        if (detail>=0) CHECK(std::any_of(shell.mesh.begin(),shell.mesh.end(),[&](const auto& v){
            return v.windowId==gen::kIndoorSurface && v.normal.y>.99f &&
                   std::abs(v.pos.y-room->floors[9].base)<.001f;
        }));
    }
}

TEST_CASE("a coarse setback terrace cannot seal the storey above it") {
    const gen::Footprint base{{-15,-16},{15,16}},tier=base.inset(3.f);
    for (int lod:{0,1,2}) {
        std::vector<Vertex> mesh;
        MeshBuilder m(mesh);
        gen::flatRoof(m,base,8.f,.9f,gen::blast::charred,lod,&tier);
        CHECK_FALSE(blocked(mesh,{0,8.5f,0},{0,1,0}));
        CHECK(blocked(mesh,{13.5f,8.5f,0},{0,1,0}));
    }
}

#include "parcel_fire.hpp"
