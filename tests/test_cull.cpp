#include "cull.hpp"
#include "tree_batch.hpp"
#include "street_visibility.hpp"
#include "rng.hpp"
#include "shadow.hpp"
#include "shadow_clip.hpp"
#include "street_lights.hpp"
#include "vertex_pack.hpp"
#include "mesh.hpp"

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

TEST_CASE("packed mesh bounds keep extremes in every group and remainder") {
    std::vector<PackedVertex> vertices;
    cull::Aabb reference;
    CHECK(cull::bounds(vertices).empty());
    for (int i=0;i<73;++i) {
        auto& v=vertices.emplace_back();
        v.pos={float(i-50),float(30-i),float((i*37)%59-20)};
        reference.min=glm::min(reference.min,v.pos);
        reference.max=glm::max(reference.max,v.pos);
        const auto box=cull::bounds(vertices);
        CAPTURE(i);
        CHECK(box.min==reference.min);
        CHECK(box.max==reference.max);
    }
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

TEST_CASE("street visibility skips a whole static cell only under complete cover") {
    const cull::Aabb cell{{455,0,-1800},{711,50,-1544}};
    const cull::Shell wall{{10,-22},{0,1},{8,4},0,18};
    auto v=street();
    CHECK_FALSE(v.hiddenCell(cell,-1.f));
    v.add(wall,{});
    CHECK(v.hiddenCell(cell,-1.f));
    CHECK(v.hiddenCell(cell,0.f));
    CHECK_FALSE(v.hiddenCell(cell,.5f));
    CHECK_FALSE(v.hiddenCell({cell.min,{711,1700,-1544}},-1.f));
    CHECK_FALSE(v.hiddenCell({{10,0,-1800},cell.max},-1.f));
    CHECK_FALSE(v.hiddenCell({{-128,0,-128},{128,12,128}},-1.f));
    auto above=street({0,18,0});
    above.add(wall,{});
    CHECK_FALSE(above.hiddenCell(cell,-1.f));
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

TEST_CASE("street visibility clips a side wall across the camera without closing the street") {
    for (float side:{-1.f,1.f}) {
        auto v=street();
        v.add({{side*10,-5},{0,1},{6,12},0,14},{});
        CHECK(v.hidden(box({side*56,2,-80},1)));
        CHECK_FALSE(v.hidden(box({0,2,-80},1)));
        CHECK_FALSE(v.hidden(box({side*4,2,-5},1)));
        const auto edge=box({side*121,5,-95},26);
        CHECK_FALSE(v.hidden(edge));
        CHECK(v.hiddenCell(edge,-1.f));
        CHECK_FALSE(v.hiddenCell(edge,.8f));
        CHECK_FALSE(v.hiddenCell({edge.min,{edge.max.x,140,edge.max.z}},-1.f));
    }
    auto inside=street();
    inside.add({{0,-2},{0,1},{6,4},0,10},{});
    CHECK_FALSE(inside.hidden(box({0,2,-80},1)));
}

TEST_CASE("street visibility never hides a target with an exposed sightline") {
    Rng r(3924);
    int rejected=0;
    for (int i=0;i<180;++i) {
        const glm::vec3 eye={0,2,0};
        auto v=street(eye,r.uniform(-1.3f,1.3f));
        const float a=r.uniform(-3.f,3.f);
        const cull::Shell s{{r.uniform(-12,12),-(i<90 ? r.uniform(17,36) : r.uniform(.25f,8.f))},{std::sin(a),std::cos(a)},
                            {r.uniform(2,12),r.uniform(2,10)},0,r.uniform(7,22)};
        v.add(s,{0,0,0});
        for (int j=0;j<90;++j) {
            const auto b=box({r.uniform(-45,45),r.uniform(-3,24),-r.uniform(27,110)},r.uniform(.1f,4.f));
            if (!v.hidden(b)) continue;
            ++rejected;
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
    // Above the roofs the mask is off, but building 4 is still off screen.
    const std::vector<unsigned> aerial{0,96,120,30};
    CHECK(collect(0,150)==aerial);
    CHECK(behindWalls==0);
    // The full-draw reference must bypass the frustum as well as the mask.
    v.begin(kViewProj,{0,42,0},false);
    const std::vector<unsigned> full{0,150};
    CHECK(collect(0,150)==full);
    CHECK(behindWalls==0);
}

TEST_CASE("street lamps fade before replacement and never overwrite a fire patch") {
    lighting::StreetLights lights;
    const glm::vec3 eye(0,0,0);
    for (int i=80;i>=1;--i) lights.add({0,0,float(i),1},eye);
    fire::FacadeBlock block;
    lights.pack(block);
    CHECK(block.header.y==lighting::StreetLights::limit);
    CHECK(block.header.z==441.f);
    CHECK(block.patches.back().span.z==1.f);
    CHECK(block.patches.back().frame.z==2.f);
    CHECK(block.patches[fire::FacadeBlock::limit-5].centre.z==20.f);
    block.header.x=fire::FacadeBlock::limit-1;
    auto& lastFire=block.patches[fire::FacadeBlock::limit-2].span;
    lastFire.z=105;
    lights.pack(block);
    CHECK(block.header.y==4.f);
    CHECK(block.header.z==25.f);
    CHECK(lastFire.z==105.f);
    block.header.x=fire::FacadeBlock::limit;
    block.patches.back().span.z=1e5f;
    lights.pack(block);
    CHECK(block.header.y==0);
    CHECK(block.patches.back().span.z==1e5f);
    block.pack({},{});
    CHECK(block.header==glm::vec4(0));
}

TEST_CASE("street lamps keep local precision after an origin shift") {
    struct LitCell {
        glm::dvec3 origin;
        std::vector<glm::vec4> lamps;
    };
    const glm::dvec3 origin(5200000.,0.,-4630000.);
    const LitCell near{origin+glm::dvec3(3.125,0,-1.25),{{.25f,3.33f,2.f,1.f}}};
    const LitCell far{origin+glm::dvec3(510,0,0),{{.5f,5.25f,0.f,1.58f}}};
    const std::array cells{std::pair{0,far},std::pair{1,near}};
    fire::FacadeBlock block;
    lighting::streetLights(block,cells,origin,glm::vec3(1));
    CHECK(block.header.y==1);
    CHECK(block.patches.back().span==glm::vec4(3.375f,3.33f,.75f,1.f));
    lighting::streetLights(block,cells,origin,glm::vec3(0,150,0));
    CHECK(block.header.y==0);
}

TEST_CASE("shop windows light the pavement once per frontage and go dark when removed") {
    std::vector<Vertex> v;
    MeshBuilder m(v);
    m.surface={Material::Glass};
    m.windowId=0x20000001u;
    for (float x:{0.f,1.8f,5.f}) m.quad({x,1.8f,5.f},{.86f,0,0},{0,1.45f,0});
    const auto shops=pack::indexedCell(v);
    REQUIRE(shops.lamps.size()==2);
    CHECK(shops.lamps[0].y==doctest::Approx(1.8f));
    CHECK(shops.lamps[0].z>5.f);
    CHECK(shops.lamps[0].w<1.f);
    for (auto& vertex:v) vertex.windowId=0x10000001u;
    CHECK(pack::indexedCell(v).lamps.empty());
    v.clear();
    CHECK(pack::indexedCell(v).lamps.empty());
}

TEST_CASE("street visibility clips shadow casters to the light and preserves off-camera blocks") {
    auto v=street();
    v.add({{0,-12},{0,1},{5,4},0,18},{0,0,0});
    const auto light=cull::frustum(glm::ortho(-25.f,25.f,-5.f,70.f,-95.f,95.f));
    const std::vector<cull::Building> buildings{
        {30,60,1,box({0,2,-30},1),{}}, {60,81,2,box({0,2,50},1),{}},
        {81,96,3,box({26.12f,2,-5},1),{}}, {96,120,4,box({200,2,-37},1),{}}};
    CHECK(v.hidden(buildings[0].bounds));
    const auto collect=[&](glm::vec3 offset,unsigned first,unsigned end) {
        std::vector<unsigned> runs;
        const auto count=v.drawShadow(light,offset,.1f,buildings,first,end,
            [&](auto at,auto length){runs.push_back(at);runs.push_back(length);});
        runs.push_back(count);
        return runs;
    };
    const std::vector<unsigned> streetLevel{0,96,120,30,126},inside{18,78,78};
    CHECK(collect({},0,150)==streetLevel);
    CHECK(collect({},18,105)==inside);
    const std::vector<unsigned> moved{0,30,96,54,84};
    CHECK(collect({-200,0,0},0,150)==moved);
    v=street({0,42,0});
    // The light volume is independent of the street mask.
    CHECK(collect({},0,150)==streetLevel);
    v.begin(kViewProj,{0,42,0},false);
    const std::vector<unsigned> full{0,150,150};
    CHECK(collect({},0,150)==full);
}

TEST_CASE("shadow casters survive camera motion, full terrain morph and grazing light") {
    const glm::vec3 eye(105,34,168);
    constexpr float fov=1.1f,aspect=1.75f;
    const auto normal=glm::normalize(glm::vec3(.3f,.6f,-.5f));
    cull::Frustum open;
    open.planes.fill({0,0,0,1});
    for (glm::vec3 forward: {glm::vec3(0,0,-1),glm::normalize(glm::vec3(.7f,-.6f,.2f))})
        for (auto light:{shadow::kSunDir,glm::vec3(0,1,0),glm::normalize(glm::vec3(-1,.03f,.06f)),forward,-forward})
            for (int level:{0,1}) {
                const float near=shadow::kSplits[level]*(level ? .85f : 1.f);
                const float far=shadow::kSplits[level+1];
                const auto corners=shadow::sliceCorners(eye,forward,fov,aspect,near,far);
                const auto cascade=shadow::fitCascade(eye,forward,fov,aspect,near,far,light);
                const auto texel=cascade.texelWorld;
                for (float margin:{64.f,shadow::terrainMargin(level,.85)}) {
                    const cull::ShadowVolume shape(open,corners,light,far,texel,true,margin);
                    REQUIRE(shape.count>=3);
                    REQUIRE(shape.count<=shape.sides.size());
                    for (auto v:corners) for (float distance:{0.f,160.f,600.f})
                        for (float delta:{-margin,0.f,margin}) for (float sign:{-1.f,1.f}) {
                            const auto shifted=v+normal*sign*(.015f*far+4.f*texel)+glm::vec3(0,delta,0);
                            CHECK(cull::visible(shape,box(shifted+distance*light,.002f)));
                        }
                }
            }
}

TEST_CASE("a shadow slice rejects casters that cannot reach the view") {
    const glm::vec3 eye(0,0,0),forward(0,0,-1),light(0,1,0);
    const auto corners=shadow::sliceCorners(eye,forward,1.f,1.5f,1.f,320.f);
    const auto cascade=shadow::fitCascade(eye,forward,1.f,1.5f,1.f,320.f,light);
    const cull::ShadowVolume shape(cull::frustum(cascade.viewProj),corners,light,320.f,cascade.texelWorld);
    const auto side=box({215,12,-30},10.f);
    const cull::Aabb vehicle{{-1,0,-3},{1,2,3}};
    const auto parked=cull::parkedShadowBounds(vehicle,side.min,side.max);
    REQUIRE(cull::visible(shape.box,parked));
    CHECK_FALSE(cull::visible(shape,parked));
    CHECK(parked.min.y<side.min.y-glm::length(vehicle.max));
    CHECK(parked.max.y>side.max.y+glm::length(vehicle.max));
    REQUIRE(cull::visible(shape.box,side));
    CHECK_FALSE(cull::visible(shape,side));
    CHECK(cull::visible(shape,side,true));
    CHECK(cull::visible(shape,box({0,100,-30},10.f)));
    CHECK(cull::visible(shape,box({215,12,-295},10.f)));
    CHECK(cull::visible(shape,box({210,120,-80},170.f)));
}

TEST_CASE("snapping a cascade near a texel boundary keeps the far corners inside") {
    const glm::vec3 eye(39.337925f,143.463019f,101.115108f), forward(-.21739454f,-.79701677f,-.56347483f);
    constexpr float fov=1.0471976f, aspect=16.f/9.f;
    const auto map=shadow::fitCascade(eye,forward,fov,aspect,40.f,320.f);
    for (auto corner:shadow::sliceCorners(eye,forward,fov,aspect,40.f,320.f)) {
        const auto clip=map.viewProj*glm::vec4(corner,1);
        CHECK(glm::abs(clip.x)<=clip.w);
        CHECK(glm::abs(clip.y)<=clip.w);
    }
}

TEST_CASE("low sunlight projects shade into view from a tree outside the frustum") {
    const auto view=cull::frustum(kViewProj);
    const auto cell=box({110,0,-45},8);
    const auto radius=tree_batch::rootRadius(gen::Model::GrandPine,{})*1.25f;
    CHECK_FALSE(cull::visible(view,cell));
    CHECK(cull::visible(view,tree_batch::projectorBounds(cell,radius,{1,.3f,0})));
    CHECK_FALSE(cull::visible(view,tree_batch::projectorBounds(cell,radius,{-1,.3f,0})));
}

TEST_CASE("a fading snag keeps the low-angle alpha pass through its own fade range") {
    for (int phase:{0,1}) {
        const auto draw=[&](float x,bool snags) {
            return tree_batch::needsGroups(phase,{0,2,0},{x,0,-12},{x+24,40,12},551,3250,4200,snags);
        };
        CHECK_FALSE(draw(700,false));
        CHECK(draw(700,true));
        CHECK(draw(1249,true));
        CHECK_FALSE(draw(1251,true));
    }
}
