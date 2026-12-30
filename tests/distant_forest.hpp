#pragma once

#include "camera.hpp"
#include "gen/distant_forest.hpp"
#include "gen/far_terrain.hpp"
#include "mesh_checks.hpp"
#include "shared_plan.hpp"
#include "vertex_pack.hpp"

namespace treeline_tests {
using namespace gen::treeline;

TEST_CASE("distant forest: grouped crowns keep stable positions and avoid roads, water and steep slopes") {
    const auto floor=[](glm::vec2 p)->std::optional<float>{
        if (p.y<256.f) return {};
        return 32.f+.027f*p.x+.071f*p.y;
    };
    Clearings clearings(2048.f);
    clearings.mark({900,-10},{935,2130});
    const auto make=[&](float density,float paving,const auto& height){
        std::vector<Vertex> out;
        add(out,42,{-2300,257},2048.f,clearings,[&](int,int,glm::vec2) {
            return Cover{density,paving};
        },height);
        return out;
    };
    const auto full=make(.88f,0.f,floor);
    REQUIRE(full.size()>6*500);
    CHECK(full.size()<=6*1024);
    CHECK(full.size()%6==0);
    mesh_checks::checkValid(full);
    const auto repeat=make(.88f,0.f,floor);
    REQUIRE(repeat.size()==full.size());
    CHECK(pack::indexedCell(full).vertices.size()==full.size()*2/3);
    int misplaced=0;
    for (std::size_t i=0;i<full.size();++i) {
        const auto& v=full[i];
        const auto p=glm::vec2(v.pos.x,v.pos.z);
        const auto y=floor(p);
        if (!y || (p.x>=900.f && p.x<=935.f) || std::abs(v.pos.y-v.uv.y+.48f-*y)>.001f ||
            v.windowId!=kCrowns || v.pos!=repeat[i].pos || v.color!=repeat[i].color ||
            v.color.x<=0.f || v.color.x>=1.f) ++misplaced;
    }
    CHECK(misplaced==0);
    CHECK(make(.04f,0.f,floor).empty());
    CHECK(make(.88f,.8f,floor).empty());
    CHECK(make(.88f,0.f,[](glm::vec2){return std::optional<float>(-5.f);}).empty());
    CHECK(make(.88f,0.f,[](glm::vec2){return std::optional<float>(880.f);}).empty());
    CHECK(make(.88f,0.f,[](glm::vec2 p){return std::optional<float>(p.x);}).size()<full.size()/4);
}

TEST_CASE("distant forest: the camera shares the streamed horizon through cruise") {
    Camera camera;
    CHECK(camera.far()==Camera::kFar);
    float previous=camera.far();
    for (int h=0;h<12000;h+=50) {
        camera.pos.y=float(h);
        CHECK(camera.far()>=world::flightHorizon(h));
        CHECK(camera.far()>=previous);
        previous=camera.far();
    }
    camera.pos.y=7100.f;
    const auto clip=camera.proj(16.f/9.f)*glm::vec4(0.f,-7100.f,-100000.f,1.f);
    CHECK(clip.z>0.f);
    CHECK(clip.z<clip.w);
}

TEST_CASE("distant forest: wooded slopes hand over to the horizon surface" * doctest::test_suite("full")) {
    const auto& plan=plan42();
    const auto p=plan.island().mainCentre()-plan.island().beachDir()*215000.;
    for (int level:{0,1,2}) {
        const auto cell=glm::ivec2(glm::floor(p/world::kFarTile[level]));
        const auto mesh=world::farTerrain(plan,{level,cell.x,cell.y});
        auto count=std::count_if(mesh.begin(),mesh.end(),[](auto& v){return v.windowId==kCrowns;});
        const auto trees=std::count_if(mesh.begin(),mesh.end(),[](auto& v) {
            return v.material==std::uint32_t(Material::Ground) && v.uv.x>.25f;
        });
        CAPTURE(level);
        CHECK(trees>100);
        if (level==2) CHECK(count==0);
        else {
            CHECK(count>=6*24);
            CHECK(count<=6*1024);
            MESSAGE("LOD "<<level<<", "<<count/6<<" treetop groups, "<<trees<<" forest ground vertices");
        }
    }
}

}
