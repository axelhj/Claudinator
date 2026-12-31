#include "gen/grass.hpp"
#include "shadow.hpp"
#include "plant_shadows.hpp"
#include "gen/woodland_growth.hpp"

#include <doctest.h>
#include <array>
#include <cmath>

namespace {
using namespace gen;

TEST_CASE("understory: shadow batches keep the same visible casters and isolate every parked slot list") {
    std::vector<InstanceGroup> groups;
    std::uint32_t slot=0;
    const auto put=[&](Model m,std::uint32_t n,float x) {
        const glm::vec3 at(x,0,0);
        groups.push_back({m,slot,n,at,at+1.f,1.f});
        slot+=n;
    };
    put(Model::PineA,6,9);
    put(Model::PineA,3,200);
    put(Model::PineA,1,-1);
    put(Model::PineA,1,7);
    put(Model::Bracken,36,4);
    put(Model::BushA,2,60);
    put(Model::BushA,5,80);
    put(Model::BushA,3,220);
    put(Model::FormulaRed,2,9);
    put(Model::FormulaRed,1,11);
    put(Model::Bin,4,18);
    put(Model::Bin,4,20);
    put(Model::Bin,3,130);
    struct Pass {
        std::uint32_t first,count;
        int lod;
        bool bind;
        bool operator==(const Pass&) const = default;
    };
    std::vector<Pass> actual;
    tree_batch::shadows(groups,{},0,[](const auto& g,int){return g.lo.x>=0;},
        [&](const auto& g,int lod,bool bind){actual.push_back({g.first,g.count,lod,bind});});
    const std::vector<Pass> expected{{0,9,1,true},{10,1,1,false},{47,2,0,false},{49,5,1,false},
                                     {57,2,0,true},{59,1,0,true},{60,8,0,true}};
    CHECK(actual==expected);
}

TEST_CASE("understory: only overlapping crowns make a woodland floor") {
    std::vector<Plant> trees={{Model::BroadleafA,{10,0,10}},{Model::GrandPine,{17,0,17}}};
    CHECK(woodland::Understory(trees,false).shade({13,13})==glm::vec2(0));
    trees.push_back({Model::PineA,{24,0,10}});
    const woodland::Understory canopy(trees,false);
    CHECK(canopy.shade({17,13}).x>.35f);
    CHECK(canopy.shade({17,13}).y>.51f);
    CHECK(canopy.shade({17,13}).y<.94f);
    CHECK(canopy.shade({50,60}).x==0.f);
    CHECK(canopy.shade({256,256}).x==0.f);
}

TEST_CASE("understory: deterministic drifts, pine litter, slope alignment and tropical leaves") {
    for (bool tropical:{false,true}) {
        std::vector<Plant> trees;
        for (int j=0;j<=32;++j) for (int i=0;i<=32;++i)
            trees.push_back({tropical ? Model::PalmA : Model::PineA,{float(i*8),0.f,float(j*8)}});
        const woodland::Understory floor(trees,tropical);
        std::vector<Plant> growth;
        std::array<int,kModelCount> count{};
        float gradeError=0.f;
        const glm::vec2 slope(.21f,-.1f);
        for (int j=0;j<100;++j) for (int i=0;i<100;++i) {
            const glm::vec3 at(16.f+i*.8f,10.f,16.f+j*.8f);
            Rng r(rng::hash(42,j,i));
            if (floor.scatter(growth,r,at,slope,.3f,.21f,.1f)!=woodland::Understory::Layer::Plant) continue;
            const auto& p=growth.back();
            ++count[int(p.model)];
            if (p.model==Model::Brushwood || p.model==Model::PineLitter)
                gradeError=std::max(gradeError,std::abs(glm::dot(slope,glm::vec2(std::cos(p.yaw),-std::sin(p.yaw)))));
        }
        const auto n=[&](Model m){return count[int(m)];};
        CHECK(growth.size()>2400);
        CHECK(growth.size()<5600);
        CHECK(n(Model::Bracken)>400);
        CHECK(n(Model::WoodGrass)>100);
        CHECK(n(Model::Brushwood)>60);
        CHECK(gradeError<=.032f);
        if (tropical) {
            CHECK(n(Model::Heliconia)>32);
            CHECK(n(Model::Bamboo)>100);
            CHECK(n(Model::ElephantEar)>820);
            CHECK(n(Model::PineLitter)==0);
        } else {
            CHECK(n(Model::PineLitter)>200);
            CHECK(n(Model::Wildflower)>24);
            CHECK(n(Model::ElephantEar)==0);
            CHECK(n(Model::Bamboo)==0);
        }
        const auto a=packPlants(growth);
        // Keep the bounds tight enough to reject foliage beyond the fade
        // without dropping a single visible root.
        for (const auto& group:a.groups) {
            if (!groundDetail(group.model)) continue;
            const auto span=group.hi-group.lo;
            CHECK(span.x<8.f);
            CHECK(span.z<8.f);
            for (auto k=group.first;k<group.first+group.count;++k) {
                const auto p=a.data[k].pos;
                REQUIRE(glm::clamp(p,group.lo,group.hi)==p);
            }
        }
        std::reverse(growth.begin(),growth.end());
        const auto b=packPlants(growth);
        REQUIRE(a.data.size()==b.data.size());
        for (std::size_t k=0;k<a.data.size();++k) {
            CHECK(a.data[k].pos==b.data[k].pos);
            CHECK(a.data[k].scale==b.data[k].scale);
        }
    }
}

TEST_CASE("understory: solid local models leave no distant draws or shadow casters") {
    for (int i=int(Model::WoodGrass);i<=int(Model::Bamboo);++i) {
        const auto model=Model(i);
        CAPTURE(i);
        CHECK_FALSE(castsShadow(model));
        CHECK_FALSE(smallProp(model));
        CHECK(plantVisibility(model).y<=kGrassFar);
        CHECK(plantVisibility(model).x<plantVisibility(model).y);
        CHECK(plantMesh(model,1).empty());
        CHECK(plantMesh(model,2).empty());
        const auto mesh=plantMesh(model,0);
        CHECK(mesh.size()>=90);
        CHECK(mesh.size()<1200);
        int invalid=0;
        for (const auto& v:mesh)
            if (!std::isfinite(glm::length(v.pos)) || std::abs(glm::length(v.normal)-1.f)>.002f ||
                !std::isfinite(glm::length(v.normal)) || gen::isCutout(v)) ++invalid;
        CHECK(invalid==0);
    }
}
}

namespace shade_check {
using glm::smoothstep;
using glm::vec2,glm::floatBitsToUint,glm::normalize,glm::sign;
using uint=std::uint32_t;
#include "../shaders/grass_grade.glsl"

TEST_CASE("understory: every blade row sits on the tilted ground at any yaw and fade") {
    using namespace gen;
    for (const auto model:{Model::GrassA,Model::GrassB}) {
        const auto mesh=plantMesh(model,0);
        float worst=0;
        for (const auto slope:{vec2(.0f),vec2(.12f,-.17f),vec2(-.32f,.32f),vec2(-.3f,-.22f)})
            for (float yaw:{.0f,.49f,1.58f,3.98f,5.86f}) {
                const Plant p{model,{81,72,17},yaw,.89f,{.734f,1.07f,1.562f},slope.x,slope.y};
                const auto g=packPlants({p}).data.front();
                CHECK(g.pos==p.pos);
                CHECK(g.yaw==p.yaw);
                CHECK(g.scale==p.scale);
                CHECK(glm::length(g.tint-p.tint)<.0005f);
                const auto tint=vec2(g.tint.r,g.tint.b);
                const float c=std::cos(g.yaw),s=std::sin(g.yaw);
                for (const auto& v:mesh) {
                    const auto id=v.windowId^((floatBitsToUint(g.yaw)*0x9E3779B1u)&0x0FFFFF00u);
                    const auto root=grassScatter(vec2(v.pos.x,v.pos.z),v.uv.x,id);
                    const auto d=glm::mat2(c,-s,s,c)*root;
                    const float plane=glm::dot(d,slope);
                    const float height=grassRise(tint,d);
                    worst=std::max(worst,std::abs(plane-height));
                    for (float fade:{1.f,.31f,0.f}) {
                        const float y=height+fade*g.scale*v.pos.y;
                        if (v.pos.y<0.f) CHECK(y<=plane+.0004f);
                        else CHECK(y>=plane-.0004f);
                    }
                }
            }
        CHECK(worst<.0004f);
    }
}

TEST_CASE("understory: grass fans out without moving the last LOD or crossing the root envelope") {
    using namespace gen;
    for (const auto model:{Model::GrassA,Model::GrassB}) {
        const auto mesh=plantMesh(model,0);
        for (float yaw:{.0f,.49f,1.58f,3.98f,5.86f}) {
            int left=0,right=0;
            auto at = [&](const Vertex& v) {
                const auto id=v.windowId^((floatBitsToUint(yaw)*0x9E3779B1u)&0x0FFFFF00u);
                return grassScatter(vec2(v.pos.x,v.pos.z),v.uv.x,id);
            };
            for (std::size_t k=0;k<mesh.size();k+=6) {
                const auto& a=mesh[k];
                const auto& b=mesh[k+1];
                auto p=at(a), q=at(b);
                CHECK(glm::length(p)<1.07f);
                CHECK(glm::length(q)<1.07f);
                CHECK(q==at(mesh[k+2]));
                CHECK(p==at(mesh[k+5]));
                if (a.pos.z==0.f) {
                    CHECK(p==vec2(a.pos.x,0.f));
                    CHECK(q==vec2(b.pos.x,0.f));
                }
                auto axis=glm::normalize(q-p);
                left+=int(axis.y<-.3f);
                right+=int(axis.y>.3f);
                float span=glm::length(q-p)/(b.pos.x-a.pos.x);
                CHECK(span>.90f);
                CHECK(span<1.10f);
            }
            CHECK(left>=3);
            CHECK(right>=3);
        }
    }
}

#include "../shaders/woodland_shade.glsl"

TEST_CASE("woodland shade: leave the mapped area alone and finish at twice the cascade range") {
    const auto end=shadow::kSplits.back();
    const auto opacity=[&](float distance,float radius,float height=0.f) {
        return woodlandShade(end,distance,distance,radius,height);
    };
    CHECK(opacity(.85f*end,0)==0.f);
    CHECK(opacity(.925f*end,0)==doctest::Approx(.5f*opacity(end,0)));
    CHECK(opacity(1.35f*end,0)>.4f);
    CHECK(opacity(1.85f*end,0)<opacity(1.35f*end,0));
    CHECK(opacity(2.f*end,0)==0.f);
    CHECK(opacity(3.f*end,0)==0.f);
    CHECK(woodlandShade(end,.5f*end,1.3f*end,0,0)==0.f);
    CHECK(opacity(end,0,.7f)==0.f);
    CHECK(opacity(end,1.f,.24f)>.06f);
    float previous=1.f;
    for (int i=0;i<=200;++i) {
        const float amount=opacity(end,i*.01f);
        CHECK(amount<=previous);
        CHECK(amount>=0.f);
        previous=amount;
    }
    CHECK(previous==0.f);
}
}
