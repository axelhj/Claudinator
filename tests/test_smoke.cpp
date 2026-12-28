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

TEST_CASE("blast smoke grows upwards and then lifts clear of the ground while fading") {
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
    CHECK(std::min_element(faint.begin(),faint.end(),height)->pos.y>170.);
    CHECK(opacity(faint)<.25f*opacity(mature));
    CHECK(sample(105,0).empty());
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
