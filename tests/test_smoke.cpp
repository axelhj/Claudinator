#include "smoke.hpp"

#include <doctest.h>
#include <algorithm>
#include <array>
#include <cmath>

namespace {

std::vector<fx::Particle> plume(double distance,float strength,double seconds=17.) {
    std::vector<fx::Particle> out;
    const std::array sources{smoke::Source{{0,0,0},strength}};
    smoke::append(out,sources,{0,0,distance},seconds);
    return out;
}

float opacity(const std::vector<fx::Particle>& out) {
    float sum=0;
    for (const auto& puff : out) sum+=puff.shade;
    return sum;
}

}

TEST_CASE("every active fire makes a rising column that weakens with distance") {
    double previous=0;
    for (float strength : {.24f,.6f,1.f,2.f,4.f}) {
        const auto smoke=plume(200,strength);
        REQUIRE(!smoke.empty());
        const auto highest=std::max_element(smoke.begin(),smoke.end(),[](auto& a,auto& b){return a.pos.y<b.pos.y;});
        CHECK(highest->pos.y>previous);
        const glm::dvec2 drift(highest->pos.x,highest->pos.z);
        CHECK(glm::dot(drift,glm::dvec2(smoke::kWind))>0.);
        CHECK(glm::length(drift)<.6*highest->pos.y);
        previous=highest->pos.y;
        for (auto& puff : smoke) {
            REQUIRE(puff.kind==fx::Kind::Plume);
            CHECK(puff.age>=0.f);
            CHECK(puff.age<1.f);
            CHECK(puff.size>0.f);
            CHECK(puff.shade>0.f);
            CHECK(puff.shade<1.f);
        }
    }
    CHECK(previous>600.);
    CHECK(opacity(plume(35000.,4.f))>4.f);
    CHECK(opacity(plume(45000.,4.f))<opacity(plume(35000.,4.f)));
    CHECK(plume(35000.,1.f).empty());
    CHECK(plume(66000.,8.f).empty());
    CHECK(plume(0.,0.f).empty());
}

TEST_CASE("blast smoke rises and fades without lifting the whole column off its source") {
    const auto sample=[](float age,float opacity) {
        std::vector<fx::Particle> out;
        const std::array sources{smoke::Source{{0,0,0},3.65f,age,opacity}};
        smoke::append(out,sources,{1000,0,0},age);
        return out;
    };
    auto fresh=sample(1,1), mature=sample(34,1), faint=sample(83,.12f);
    const auto height=[](const auto& a, const auto& b){return a.pos.y<b.pos.y;};
    REQUIRE(!fresh.empty());
    REQUIRE(!mature.empty());
    REQUIRE(!faint.empty());
    CHECK(std::max_element(fresh.begin(),fresh.end(),height)->pos.y<50.);
    CHECK(std::max_element(mature.begin(),mature.end(),height)->pos.y>500.);
    for (const auto* column : {&fresh,&mature,&faint}) {
        const auto& root=*std::min_element(column->begin(),column->end(),height);
        CHECK(root.pos.y<1.);
        CHECK(root.pos.y<.25*root.size);
        CHECK(root.pos.x==0.);
        CHECK(root.pos.z==0.);
    }
    CHECK(opacity(faint)<.25f*opacity(mature));
    CHECK(sample(105,0).empty());
}

TEST_CASE("smoke stays connected through changing wind, fading and both aggregation grids") {
    const glm::dvec3 centre{7245.625,378.5,-11985.75};
    for (float strength:{.45f,1.15f,3.65f,5.8f}) {
        for (double range:{28.,305.,920.,2000.,35000.}) {
            if (range>2000. && strength<3.f) continue;
            const auto eye=centre+glm::dvec3(range,1.6,0);
            for (int step=0;step<40;++step) {
                std::vector<fx::Particle> p;
                const std::array sources{smoke::Source{centre,strength,80.f,1.f-step*.024f}};
                smoke::append(p,sources,eye,step*1.73);
                REQUIRE(!p.empty());
                CHECK(std::any_of(p.begin(),p.end(),[&](const auto& q){
                    return glm::distance(q.pos,centre)<.15*q.size && q.shade>.002f;
                }));
                CHECK(p.size()<=2*smoke::kPuffs);
                // The shader feathers a billow towards its rim. Check the
                // inner 75 percent of its projected vertical interval.
                std::sort(p.begin(),p.end(),[](auto& a,auto& b){return a.pos.y<b.pos.y;});
                double top=centre.y;
                for (const auto& q:p)
                    if (q.pos.y-.375*q.size<=top) top=std::max(top,q.pos.y+.375*q.size);
                CHECK(top-centre.y>std::min(35.f,30.f*strength));
            }
        }
    }
}

TEST_CASE("distant clusters attach to a real fire instead of the air between hills") {
    const std::array sources{smoke::Source{{12,150,20},2.f,50.f,1.f,30.f},
                             smoke::Source{{136,35,131},1.f}};
    const auto columns=smoke::detail::columns(sources,{3000,70,0});
    REQUIRE(columns.size()==1);
    CHECK(columns.front().origin==glm::dvec3(12,120,20));
    const auto close=smoke::detail::columns(sources,{21,129,20});
    CHECK(std::any_of(close.begin(),close.end(),[&](auto& c){ return c.origin==sources[0].at; }));
    // A genuine airborne fire has no supporting terrain reference.
    const std::array sky{smoke::Source{{45,780,62},1.f}};
    const auto flying=smoke::detail::columns(sky,{3000,70,0});
    REQUIRE(flying.size()==1);
    CHECK(flying.front().origin==sky.front().at);
}

TEST_CASE("plumes follow world coordinates continuously and leave room for nearby flames") {
    const glm::dvec3 centre(4000000.003,987.,-2300000.113);
    const std::array sources{smoke::Source{centre,2}};
    const auto frame=[&](glm::dvec3 eye,double t) {
        std::vector<fx::Particle> particles{{centre,{},0,1,.5f,0,1,fx::Kind::Fire}};
        smoke::append(particles,sources,centre+eye,t);
        return particles;
    };
    auto p=frame({0,0,180.},1700.);
    auto shifted=frame({3,6,175.},1700.);
    REQUIRE(p.size()>16);
    REQUIRE(p.size()==shifted.size());
    CHECK(p.front().kind==fx::Kind::Fire);
    CHECK(p.front().pos==centre);
    for (std::size_t i=1; i<p.size(); ++i) {
        CHECK(p[i].pos==shifted[i].pos);
        CHECK(p[i].phase==shifted[i].phase);
    }
    auto later=frame({0,0,180.},1700.04);
    int rising=0;
    for (std::size_t i=1; i<p.size(); ++i)
        if (std::any_of(later.begin(),later.end(),[&](const auto& q){
            return q.phase==p[i].phase && q.pos.y>p[i].pos.y && glm::distance(q.pos,p[i].pos)<1.;
        })) ++rising;
    CHECK(rising>=int(p.size())-3);
    const auto inside=p[p.size()/2];
    auto close=frame(inside.pos-centre,1700.);
    CHECK(std::none_of(close.begin()+1,close.end(),[&](auto& q){return q.phase==inside.phase;}));
}

TEST_CASE("city blocks aggregate and smoke from other directions survives a forest fire") {
    std::vector<smoke::Source> sources;
    std::vector<fx::Particle> p;
    for (int i=0;i<200;++i) sources.push_back({{30100.+i*.01,0,200.},1.f});
    smoke::append(p,sources,{},10.);
    REQUIRE(!p.empty());
    CHECK(p.size()<=smoke::kPuffs);
    CHECK(std::any_of(p.begin(),p.end(),[](auto& q){return q.pos.y>900.;}));
    for (int i=0;i<360;++i) sources.push_back({{-2100.-i*38.,10.,140.},4.f});
    for (double z : {-22000.,22000.}) sources.push_back({{0,80.,z},3.f});
    p.clear();
    smoke::append(p,sources,{},10.);
    CHECK(p.size()<=smoke::kPuffs*smoke::kMaxColumns);
    CHECK(std::any_of(p.begin(),p.end(),[](auto& q){return q.pos.x>29000.;}));
    CHECK(std::any_of(p.begin(),p.end(),[](auto& q){return q.pos.z>21000.;}));
    CHECK(std::any_of(p.begin(),p.end(),[](auto& q){return q.pos.z<-21000.;}));
}
