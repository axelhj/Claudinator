#include "cull.hpp"
#include "street_visibility.hpp"
#include "rng.hpp"
#include "shadow.hpp"

#include <doctest.h>

#include <glm/gtc/matrix_transform.hpp>

namespace {

cull::Aabb box(glm::vec3 c, float h) { return {c - glm::vec3(h), c + glm::vec3(h)}; }

                                                                                
const glm::mat4 kViewProj =
    glm::perspective(glm::radians(90.0f), 1.0f, 1.0f, 100.0f) *
    glm::lookAt(glm::vec3(0.0f), glm::vec3(0, 0, -1), glm::vec3(0, 1, 0));

}              

TEST_CASE("bounds of vertices") {
    std::vector<Vertex> v;
    addBox(v, {1, 2, 3}, {0.5f, 1.0f, 2.0f}, {Material::Concrete});
    const cull::Aabb b = cull::bounds(v);
    CHECK(b.min == glm::vec3(0.5f, 1.0f, 1.0f));
    CHECK(b.max == glm::vec3(1.5f, 3.0f, 5.0f));
    CHECK(cull::bounds(std::vector<Vertex>{}).empty());
    CHECK(!b.empty());
}

TEST_CASE("perspective frustum keeps boxes in front and drops the rest") {
    const cull::Frustum f = cull::frustum(kViewProj);
    CHECK(cull::visible(f, box({0, 0, -10}, 1)));                        
    CHECK(cull::visible(f, box({0, 0, -100.5f}, 1)));                             
    CHECK(cull::visible(f, box({10.5f, 0, -10}, 1)));                              
    CHECK(!cull::visible(f, box({0, 0, 10}, 1)));                
    CHECK(!cull::visible(f, box({0, 0, -200}, 1)));                          
    CHECK(!cull::visible(f, box({30, 0, -10}, 1)));                        
    CHECK(!cull::visible(f, box({0, -30, -10}, 1)));            
                                                                             
    CHECK(cull::visible(f, {{-50, -2, -50}, {50, -2, 50}}));
}

TEST_CASE("zero-to-one clip space rejects geometry beyond the reversed-Z far plane") {
    const auto projection = glm::perspectiveRH_ZO(glm::radians(90.0f), 1.0f, 100.0f, 0.1f);
    const auto frustum = cull::frustum(projection, true);
    CHECK(cull::visible(frustum, box({0, 0, -99.0f}, 0.25f)));
    CHECK(!cull::visible(frustum, box({0, 0, -101.0f}, 0.25f)));
}

TEST_CASE("shadow cascade frustum keeps casters toward the sun") {
    const glm::vec3 pos{0, 2, 0}, fwd{0, 0, -1};
    const shadow::Cascade c = shadow::fitCascade(pos, fwd, 1.0f, 1.5f, 0.1f, 30.0f);
    const cull::Frustum f = cull::frustum(c.viewProj);
    CHECK(cull::visible(f, box({0, 0, -15}, 1)));                 
                                                                                        
    CHECK(cull::visible(f, box(glm::vec3(0, 0, -15) + shadow::kSunDir * 300.0f, 1)));
    CHECK(!cull::visible(f, box({0, 0, -400}, 1)));                                      
    CHECK(!cull::visible(f, box(glm::vec3(0, 0, -15) - shadow::kSunDir * 300.0f, 1)));
}

namespace {
cull::StreetVisibility street(glm::vec3 eye={0,2,0},float angle=0.f) {
    cull::StreetVisibility v;
    const auto proj=glm::perspectiveRH_ZO(glm::radians(80.f),16.f/9.f,3000.f,.1f);
    v.begin(proj*glm::rotate(glm::mat4(1),angle,{0,0,1})*
            glm::lookAt(eye,eye+glm::vec3(0,0,-1),glm::vec3(0,1,0)),eye);
    for (float x : {-18.f,0.f,18.f}) v.survey({{x,-20},{0,1},{7,5},0,16}, {0,0,0});
    v.startMask();
    return v;
}
}

TEST_CASE("street visibility uses the local roofline and requires several real buildings") {
    CHECK(street().active());
    CHECK_FALSE(street({0,18,0}).active());
    cull::StreetVisibility v;
    v.begin(kViewProj,{0,2050,0});
    const cull::Shell tower{{0,0},{0,1},{10,8},0,120};
    v.survey(tower,{0,2000,-10});
    CHECK_FALSE(v.startMask());
    for (float x : {12.f,24.f,36.f}) v.survey({{x,-30},{0,1},{6,5},2000,2018},{0,0,0});
    CHECK_FALSE(v.startMask());
    const auto high=glm::vec3(100,2040,-40);
    v.begin(kViewProj,high);
    for (int i=0;i<4;++i) v.survey(tower,high+glm::vec3(20*i,0,-10));
    CHECK(v.startMask());
}

TEST_CASE("street visibility protects alleys, near traffic and upper floors") {
    for(float roll : {0.f,.2f,-.5f}) {
        auto v=street({0,2,0},roll);
        for(float sign : {-1.f,1.f}) v.add({{sign*10,-22},{0,1},{8,4},0,18},{0,0,0});
        CHECK(v.hidden(box({28,3,-80},1)));
        CHECK(v.hidden(box({-28,3,-80},1)));
        CHECK_FALSE(v.hidden(box({0,2,-80},1)));
        CHECK_FALSE(v.hidden(box({6,2,-12},1)));
        CHECK_FALSE(v.hidden(box({0,2,0},4)));
        CHECK_FALSE(v.hidden({{22,-1,-82},{30,78,-78}}));
        CHECK_FALSE(v.hidden(box({28,2,80},1)));
        // A newly broken wall must not keep hiding last frame's skyline.
        v=street();
        CHECK_FALSE(v.hidden(box({28,3,-80},1)));
    }
}

TEST_CASE("street visibility never hides a target with an exposed sightline") {
    Rng r(3924);
    int rejected=0;
    for (int i=0;i<90;++i) {
        const glm::vec3 eye={0,2,0};
        auto v=street(eye,r.uniform(-1.3f,1.3f));
        const float a=r.uniform(-3.f,3.f);
        const cull::Shell s{{r.uniform(-12,12),-r.uniform(17,36)},{std::sin(a),std::cos(a)},
                            {r.uniform(2,12),r.uniform(2,10)},0,r.uniform(7,22)};
        v.add(s,{0,0,0});
        for (int j=0;j<90;++j) {
            const auto b=box({r.uniform(-45,45),r.uniform(-3,24),-r.uniform(27,110)},r.uniform(.1f,4.f));
            if (!v.hidden(b)) continue;
            ++rejected;
            // Independent ray versus oriented box intersection for every corner.
            for (int k=0;k<8;++k) {
                const auto local=[&](glm::vec3 q) {
                    const auto h=glm::vec2(q.x,q.z)-s.centre;
                    return glm::vec3(glm::dot(h,glm::vec2(s.front.y,-s.front.x)),q.y,glm::dot(h,s.front));
                };
                const auto from=local(eye);
                const auto to=local({k&1 ? b.min.x:b.max.x,k&2 ? b.min.y:b.max.y,k&4 ? b.min.z:b.max.z});
                const auto t0=(glm::vec3(-s.half.x,s.bottom,-s.half.y)-from)/(to-from);
                const auto t1=(glm::vec3(s.half.x,s.top,s.half.y)-from)/(to-from);
                const auto lo=glm::min(t0,t1),hi=glm::max(t0,t1);
                const float entry=std::max({lo.x,lo.y,lo.z,0.f}),exit=std::min({hi.x,hi.y,hi.z,1.f});
                REQUIRE(entry<exit);
            }
        }
    }
    CHECK(rejected>500);
}

TEST_CASE("street visibility clips only complete opaque building spans, coalescing survivors") {
    auto v=street();
    v.add({{0,-12},{0,1},{5,4},0,18},{0,0,0});
    const std::vector<cull::Building> buildings{
        {30,60,1,box({0,2,-30},1),{}}, {60,81,2,box({0,2,-50},1),{}},
        {81,96,3,box({0,2,-5},1),{}}, {96,120,4,box({200,2,-37},1),{}}};
    std::uint32_t behindWalls=0;
    const auto collect=[&](unsigned first,unsigned end) {
        behindWalls=0;
        std::vector<unsigned> runs;
        v.draw(cull::frustum(kViewProj),{0,0,0},buildings,first,end,
               [&](auto start,auto count){runs.push_back(start);runs.push_back(count);},&behindWalls);
        return runs;
    };
    const std::vector<unsigned> all{0,30,81,15,120,30},mid{81,15},glass{120,30};
    CHECK(collect(0,150)==all);
    CHECK(behindWalls==17);
    CHECK(collect(45,102)==mid);
    CHECK(behindWalls==12);
    CHECK(collect(120,150)==glass);
    v=street({0,42,0});
    const std::vector<unsigned> aerial{0,150};
    CHECK(collect(0,150)==aerial);
    CHECK(behindWalls==0);
}
