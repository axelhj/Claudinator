#include "gen/dugout_cut.hpp"

#include <doctest.h>
#include <algorithm>
#include <cmath>

namespace {
using Positions=std::vector<glm::vec3>;

void tile(Positions& p, float x, float z, float size) {
    const auto at=[](float u,float v) { return glm::vec3(u,20.5f+.03125f*(v-128.f),v); };
    const auto a=at(x,z), b=at(x+size,z), c=at(x+size,z+size), d=at(x,z+size);
    p.insert(p.end(),{a,d,b,b,d,c});
}

double area(const Positions& p) {
    double sum=0;
    for (std::size_t i=0;i<p.size();i+=3) {
        const auto a=glm::dvec3(p[i]), b=glm::dvec3(p[i+1]), c=glm::dvec3(p[i+2]);
        const double twice=glm::cross(b-a,c-a).y;
        CHECK(twice>0.);
        sum+=twice*.5;
    }
    return sum;
}

std::vector<glm::vec2> edge(const Positions& p, float x) {
    std::vector<glm::vec2> points;
    for (auto v:p) if (v.x==x && v.z>=125 && v.z<=132) points.emplace_back(v.z,v.y);
    std::sort(points.begin(),points.end(),[](auto a,auto b){return a.x<b.x;});
    points.erase(std::unique(points.begin(),points.end()),points.end());
    return points;
}
}

TEST_CASE("a rotated trench cuts the same grade through a coarse render and collision mesh") {
    const grid::CellCoord cell{-89,70};
    const auto origin=grid::cellOrigin(cell);
    battle::Dugout d;
    d.centre={origin.x+126.33,20.,origin.y+130.7};
    d.front={.6,.8};
    Positions physical;
    tile(physical,112,112,32);
    std::vector<Vertex> visual;
    for (auto p:physical)
        visual.push_back({p,{0,1,0},{p.x,p.z},{.3f,.6f,.2f},unsigned(Material::Ground),0x68108080u});
    gen::cutDugout(visual,cell,d);
    gen::cutDugout(physical,cell,d);
    REQUIRE(visual.size()==physical.size());
    CHECK(area(physical)==doctest::Approx(32.*32.-20.*2.).epsilon(.000001));
    unsigned corners=0;
    for (std::size_t i=0;i<visual.size();++i) {
        const auto& v=visual[i];
        CHECK(v.pos==physical[i]);
        CHECK(glm::length(v.normal)==doctest::Approx(1.));
        CHECK(glm::distance(v.uv,glm::vec2(v.pos.x,v.pos.z))<.00005f);
        CHECK(glm::distance(v.color,glm::vec3(.3f,.6f,.2f))<.00001f);
        const auto q=d.local(glm::dvec3(v.pos)+glm::dvec3(origin.x,0,origin.y));
        const auto dist=glm::abs(glm::vec2(q.x,q.z))-glm::vec2(10,1);
        CHECK(std::max(dist.x,dist.y)>-.00005f);
        if (std::max(dist.x,dist.y)<.00005f) {
            CHECK(q.y==doctest::Approx(0.));
            CHECK(((v.windowId>>16)&4095u)==2048u);
            if (glm::length(dist)<.00005f) corners|=1u<<((q.x>0 ? 1 : 0)+(q.z>0 ? 2 : 0));
        }
    }
    CHECK(corners==15u);
}

TEST_CASE("the graded rim is continuous across different resolutions at a negative cell boundary") {
    battle::Dugout d;
    d.centre={-256.,20.,128.25};
    d.front=glm::normalize(glm::dvec2(.31,1.));
    Positions west,east;
    for (int i=0;i<2;++i) tile(west,248,120+8*i,8);
    for (int i=0;i<4;++i) tile(east,0,120+4*i,4);
    gen::cutDugout(west,{-2,0},d);
    gen::cutDugout(east,{-1,0},d);
    const auto a=edge(west,256),b=edge(east,0);
    REQUIRE(a.size()>=4);
    REQUIRE(a.size()==b.size());
    for (std::size_t i=0;i<a.size();++i) CHECK(glm::distance(a[i],b[i])<.00001f);
}

TEST_CASE("a buried room clears hanging terrain skirts without clipping overpasses") {
    battle::Dugout d;
    d.centre={0,20,128};
    d.shelter=true;
    Positions panel={{0,20,120},{0,20,127},{0,10,120},{0,20,127},{0,10,127},{0,10,120}};
    gen::cutDugout(panel,{0,0},d);
    REQUIRE(!panel.empty());
    for (auto p:panel) CHECK(p.z<=122.f);
    Positions bridge={{-14,26,125},{-14,26,131},{14,26,131}};
    const auto expected=bridge;
    gen::cutDugout(bridge,{0,0},d);
    CHECK(bridge==expected);
}

TEST_CASE("a concrete slab touching the rim folds to grade and a slab above the ladder is removed") {
    battle::Dugout d;
    d.centre={128,20,128};
    Positions slab={{124,20.5f,127},{124,20.5f,129},{130,20.5f,129}};
    gen::cutDugout(slab,{0,0},d);
    CHECK(slab.empty());
    Positions bank={{124,20.5f,129},{124,20.5f,131},{130,20.5f,130}};
    gen::cutDugout(bank,{0,0},d);
    REQUIRE(bank.size()==3);
    CHECK(bank[0].y==doctest::Approx(20.));
    CHECK(bank[1].y==doctest::Approx(20.5));
    CHECK(bank[2].y==doctest::Approx(20.25));
}

TEST_CASE("a graded corner meets both neighbouring 4 metre terrain grids") {
    battle::Dugout d;
    d.centre={4,20,4};
    d.front=glm::normalize(glm::dvec2(1.,1.));
    Positions corner;
    tile(corner,0,0,8);
    for (auto& v:corner) v.y=20.5f;
    gen::cutDugout(corner,{0,0},d);
    const auto middle=20.f+.5f*glm::smoothstep(0.f,2.f,std::sqrt(8.f)-1.f);
    for (glm::vec3 expected : {glm::vec3(4,middle,0),glm::vec3(0,middle,4)})
        CHECK(std::any_of(corner.begin(),corner.end(),[&](auto v){return glm::distance(v,expected)<.00001f;}));
}

TEST_CASE("a coarse ground triangle spanning a dip cannot cap the mouth from above") {
    battle::Dugout d;
    d.centre={128,20,128};
    Positions physical;
    tile(physical,112,112,32);
    std::vector<Vertex> visual;
    for (auto p:physical)
        visual.push_back({{p.x,23.f,p.z},{0,1,0},{p.x,p.z},{.3f,.6f,.2f},unsigned(Material::Ground)});
    gen::cutDugout(visual,{0,0},d);
    physical.clear();
    for (auto& v:visual) physical.push_back(v.pos);
    CHECK(area(physical)==doctest::Approx(32.*32.-20.*2.));
}

TEST_CASE("courtyard: a narrow rotated basement stair cut preserves the surrounding paving") {
    Positions source;
    for (int j=0;j<4;++j) for (int i=0;i<4;++i) tile(source,120+i*4,120+j*4,4);
    for (float angle:{0.f,.223f,.713f,1.31f,2.1f,3.8f}) {
        CAPTURE(angle);
        const glm::vec2 centre(126.85f,128.54f),front(std::sin(angle),std::cos(angle)),right(front.y,-front.x);
        const glm::vec2 half(3.35f,.975f);
        std::vector<Vertex> v;
        for (auto p:source) v.push_back({p,{0,1,0},{p.x,p.z},{1,1,1},unsigned(Material::Paving)});
        gen::cutPaving(v,centre,front,half,20.86f);
        Positions after;
        for (const auto& a:v) {
            after.push_back(a.pos);
            const auto xz=glm::vec2(a.pos.x,a.pos.z);
            const auto d=xz-centre;
            const auto q=glm::abs(glm::vec2(glm::dot(d,right),glm::dot(d,front)))-half;
            CHECK(std::max(q.x,q.y)>-.00004f);
            CHECK(glm::distance(xz,a.uv)<.00004f);
            CHECK(std::abs(a.pos.y-(20.5f+.03125f*(a.pos.z-128.f)))<.00001f);
        }
        CHECK(std::abs(area(after)-(16.*16.-4.*half.x*half.y))<.0002);
    }
}
