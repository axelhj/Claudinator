#include "gen/cell.hpp"
#include "gen/city_ground.hpp"
#include "gen/craters.hpp"
#include "gen/terrain_mesh.hpp"
#include "shared_plan.hpp"
#include "detonation.hpp"
#include "world.hpp"

#include <doctest.h>
#include <algorithm>
#include <cmath>

namespace {

fire::Cell strike(const town::Plan& plan,glm::dvec2 at,grid::CellCoord cell) {
    fire::Cell damage;
    damage.coord=cell;
    const auto p=at-grid::cellOrigin(cell);
    damage.marks.push_back({{p.x,plan.island().ground(at),p.y},{},blast::FighterBomb::radius,
                            cell==grid::cellAt(at.x,at.y),true});
    return damage;
}

std::vector<glm::vec3> mesh(const town::Plan& plan,grid::CellCoord cell,int lod,const fire::Cell* damage) {
    std::vector<Vertex> vertices;
    const gen::CityGround city(plan,cell);
    gen::TerrainSurface surface(vertices,gen::terrainQuads(lod),grid::kCellSize);
    gen::addCellTerrain(vertices,plan,cell,lod,&city,surface,damage);
    CHECK(surface.quadOffsets.size()==std::size_t(surface.n*surface.n+1));
    CHECK(std::is_sorted(surface.quadOffsets.begin(),surface.quadOffsets.end()));
    CHECK(surface.quadOffsets.back()<=vertices.size());
    CHECK(std::all_of(vertices.begin(),vertices.end(),[](auto& v){
        return std::abs(glm::length(v.normal)-1.f)<.001f;
    }));
    std::vector<glm::vec3> positions;
    for (const auto& v:vertices) positions.push_back(v.pos);
    return positions;
}

float atVertex(const std::vector<glm::vec3>& triangles,glm::vec2 p) {
    float h=-1.e6f;
    for (auto v:triangles) if (v.x==p.x && v.z==p.y) h=std::max(h,v.y);
    return h;
}

TEST_CASE("dropped bombs leave a shallow bowl and a raised rim across cell borders at every LOD") {
    const auto& plan=plan42();
    const glm::dvec2 hit(-32000.,40512.);
    const auto east=grid::cellAt(hit.x,hit.y), west=grid::cellAt(hit.x-1.,hit.y);
    std::vector<float> seam;
    for (const auto cell:{east,west}) {
        const glm::vec2 p(hit-grid::cellOrigin(cell));
        const auto base=mesh(plan,cell,0,nullptr);
        auto damage=strike(plan,hit,cell);
        const auto collision=gen::collisionSurface(plan,cell,gen::planCell(plan,cell),&damage);
        const auto fine=mesh(plan,cell,0,&damage);
        REQUIRE(fine.size()>base.size());
        REQUIRE(collision.size()>=fine.size());
        CHECK(std::equal(fine.begin(),fine.end(),collision.begin()));
        const float h=atVertex(fine,p), source=atVertex(base,p);
        CHECK(h<source-1.1f);
        CHECK(h>source-1.5f);
        const float edge=atVertex(base,p+glm::vec2(0,8));
        CHECK(atVertex(fine,p+glm::vec2(0,8))==edge);
        CHECK(atVertex(fine,p+glm::vec2(0,4))>(source+edge)*.5f+.045f);
        std::vector<float> profile;
        for (int i=-11;i<=11;++i) profile.push_back(atVertex(fine,p+glm::vec2(0,.5f*i)));
        CHECK(*std::min_element(profile.begin(),profile.end())>0.f);
        if (!seam.empty()) {
            REQUIRE(seam.size()==profile.size());
            for (std::size_t i=0;i<profile.size();++i) CHECK(std::abs(seam[i]-profile[i])<.001f);
        }
        seam=profile;
        for (int lod:{1,2}) CHECK(mesh(plan,cell,lod,&damage)==fine);
        damage.marks.push_back(damage.marks.front());
        CHECK(mesh(plan,cell,0,&damage)==fine);
        const auto restored=strike(plan,hit,cell);
        CHECK(mesh(plan,cell,0,&restored)==fine);
        damage.marks.resize(1);
        damage.marks.front().dropped=false;
        CHECK(mesh(plan,cell,0,&damage)==base);
    }
}

TEST_CASE("blast marks preserve runways, roads and building foundations") {
    const auto& plan=plan42();
    const auto safe=[&](glm::dvec2 p) {
        const auto cell=grid::cellAt(p.x,p.y);
        const auto damage=strike(plan,p,cell);
        for (int lod:{0,2}) CHECK(mesh(plan,cell,lod,&damage)==mesh(plan,cell,lod,nullptr));
    };
    REQUIRE_FALSE(plan.airfields().empty());
    safe(plan.airfields().front().centre);
    const auto buildings=gen::planCell(plan,{});
    REQUIRE_FALSE(buildings.empty());
    const auto& b=buildings.front();
    const auto offset=b.footprint.centre();
    safe(b.centre+glm::vec2(b.forward.y,-b.forward.x)*offset.x+b.forward*offset.y);
    const auto& roads=plan.roads().roads;
    const auto r=std::find_if(roads.begin(),roads.end(),[](const auto& road) {
        return road.pts.size()>=2 && road.hood<0 && road.kind==town::RoadKind::Arterial;
    });
    REQUIRE(r!=roads.end());
    safe((r->pts.front()+r->pts[1])*.5);
}


TEST_CASE("blast damage keeps neighbouring buildings cullable without sealing the ruin") {
    const auto& plan=plan42();
    const auto intact=damagedCell(plan,{},1,{}).mesh.buildings;
    const auto target=std::find_if(intact.begin(),intact.end(),[](auto& b){return b.shell.valid();});
    REQUIRE(target!=intact.end());
    auto damage=std::make_shared<fire::Cell>(strike(plan,{128.,128.},{}));
    auto& ruin=damage->buildings.emplace_back();
    ruin.seed=target->seed;
    ruin.stage=fire::Stage::Rubble;
    const auto rebuilt=damagedCell(plan,{},1,damage);
    const auto& m=rebuilt.mesh;
    REQUIRE(m.buildings.size()==intact.size());
    unsigned next=m.surfaceIndices;
    for (std::size_t i=0;i<intact.size();++i) {
        const auto& b=m.buildings[i];
        CHECK(b.seed==intact[i].seed);
        CHECK(b.shell.valid()==(b.seed!=ruin.seed && intact[i].shell.valid()));
        REQUIRE(b.first>=next);
        REQUIRE(b.first<=b.end);
        REQUIRE(b.end<=m.opaqueIndices);
        next=b.end;
        CHECK(std::all_of(m.indices.begin()+b.first,m.indices.begin()+b.end,[&](auto index){
            const auto v=m.vertices[index].pos;
            return glm::all(glm::greaterThanEqual(v,b.bounds.min)) && glm::all(glm::lessThanEqual(v,b.bounds.max));
        }));
    }
    damage->excavations.push_back({1,{128.,plan.island().ground({128.,128.}),128.}});
    CHECK(damagedCell(plan,{},1,damage).mesh.buildings.empty());
}

float roadHeightAt(glm::vec2 p,const std::vector<glm::vec3>& v) {
    const auto cross=[](glm::vec2 a,glm::vec2 b){return a.x*b.y-a.y*b.x;};
    const auto flat=[](glm::vec3 a){return glm::vec2(a.x,a.z);};
    float top=-1.e6f;
    for (std::size_t i=0;i+2<v.size();i+=3) {
        const auto a=v[i],b=v[i+1]-a,c=v[i+2]-a;
        const auto det=cross(flat(b),flat(c));
        if (std::abs(det)<1.e-7f) continue;
        const auto u=cross(p-flat(a),flat(c))/det;
        const auto w=cross(flat(b),p-flat(a))/det;
        if (u>=-.0001f && w>=-.0001f && u+w<1.0001f) top=std::max(top,a.y+u*b.y+w*c.y);
    }
    return top;
}

TEST_CASE("road damage: a direct strike deforms pavement, markings and the physical surface together") {
    const auto& plan=plan42();
    CHECK(gen::pavingHit(plan,plan.airfields().front().centre).sections==0);
    for (const auto& road:plan.roads().roads) {
        if (road.layer || road.dirt || road.kind!=town::RoadKind::Arterial) continue;
        for (std::size_t i=1;i<road.pts.size();++i) {
            const auto at=(road.pts[i-1]+road.pts[i])*.5;
            const auto cell=grid::cellAt(at.x,at.y);
            const auto p=glm::vec2(at-grid::cellOrigin(cell));
            if (p.x<12 || p.y<12 || p.x>244 || p.y>244) continue;
            const auto hit=gen::pavingHit(plan,at);
            if (hit.sections!=1 || hit.radius<5.f) continue;
            const auto damage=strike(plan,at,cell);
            const auto plots=gen::planCell(plan,cell);
            const auto old=roadHeightAt(p,gen::collisionSurface(plan,cell,plots,nullptr));
            const auto dented=gen::collisionSurface(plan,cell,plots,&damage);
            const auto now=roadHeightAt(p,dented);
            CAPTURE(at.x); CAPTURE(at.y); CAPTURE(old); CAPTURE(now);
            CHECK(old-now==doctest::Approx(.225f*hit.radius).epsilon(.05));
            std::vector<glm::vec3> asphalt;
            for (const auto& vertex:gen::generateCell(plan,cell,0,&damage)) {
                if (vertex.material==unsigned(Material::Asphalt)) asphalt.push_back(vertex.pos);
                if (glm::distance(glm::vec2(vertex.pos.x,vertex.pos.z),p)<hit.radius)
                    REQUIRE(std::isfinite(glm::length(vertex.normal)));
            }
            REQUIRE_FALSE(asphalt.empty());
            CHECK(roadHeightAt(p,asphalt)==doctest::Approx(now).epsilon(.0001));
            const auto far=p+glm::vec2(8,0);
            CHECK(roadHeightAt(far,dented)==doctest::Approx(roadHeightAt(far,gen::collisionSurface(plan,cell,plots))));
            return;
        }
    }
    FAIL("No isolated road for the crater check");
}

}
