#include "gen/cell.hpp"
#include "gen/city_ground.hpp"
#include "gen/craters.hpp"
#include "gen/terrain_mesh.hpp"
#include "shared_plan.hpp"
#include "detonation.hpp"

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
    // Two cells share this hillside. Only one owns the scorch projector.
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
        // Recreate the cell after releasing the earlier damage snapshot.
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

}
