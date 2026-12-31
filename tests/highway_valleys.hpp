#pragma once

#include "mountain_handoffs.hpp"
#include "province_survey.hpp"
#include "road_mesh_samples.hpp"
#include "mesh_checks.hpp"

#include <doctest.h>
#include <cstdlib>
#include <map>

namespace viaduct_test {
using namespace pass_test;

struct Survey {
    const town::Plan& plan;
    int roads=0,spans=0,piers=0,tall=0;
    double longest=0.,highest=0.,clearance=1.e6,deepest=0.,fill=0.,grade=0.,total=0.,elevated=0.;
    const town::Viaduct* best=nullptr;
    const town::Viaduct* steep=nullptr;
    double peak=0.,ramp=0.,edgeJump=0.;

    void route(const town::Road& r,const std::vector<const town::Viaduct*>& decks) {
        const Route path(r);
        ++roads;
        total+=path.arc.back();
        const auto& land=plan.island();
        const auto& levels=r.profile().grade;
        for (std::size_t k=1;k<levels.size();++k)
            grade=std::max(grade,double(std::abs(levels[k]-levels[k-1]))/town::kGradeStep);
        for (double s=59.;s<path.arc.back();s+=96.) {
            const auto v=path.at(s);
            const auto gap=path.height(s)-land.groundBeforeRoadCuts(v);
            deepest=std::max(deepest,-gap);
            if (gap< -12.) {
                // A fixed-width cut must not leave a cliff at its outer
                // edge. Sample the old boundary from both sides.
                const auto axis=glm::normalize(path.at(s+1.)-path.at(s-1.));
                for (double sign:{-1.,1.}) {
                    const auto n=P(-axis.y,axis.x)*sign;
                    const auto p=v+n*terrain::Cut::kReach;
                    edgeJump=std::max(edgeJump,std::abs(land.ground(p+n*.05)-land.ground(p-n*.05)));
                }
            }
            if (std::none_of(decks.begin(),decks.end(),[&](const auto* d){return d->over(s);})) {
                fill=std::max(fill,gap);
            }
        }
        for (const auto* deck:decks) {
            if (!deck->crossing || deck->ramp>5. || deck->river) continue;
            ++spans;
            elevated+=deck->s1-deck->s0;
            longest=std::max(longest,deck->s1-deck->s0);
            REQUIRE(deck->piers.size()>=2);
            // The final eight-metre sample can land inside the far
            // cliff. Both full-width bearing seats need open ground.
            for (double s:{deck->s0,deck->s1}) for (double offset:{-12.,0.,12.}) {
                const auto p=path.at(s,offset);
                CHECK(path.height(s)-land.groundBeforeRoadCuts(p)>town::kDeckDepth);
            }
            for (double s:{deck->s0,deck->s1}) {
                const auto pitch=std::abs(path.height(s+10.)-path.height(s-10.))*.05;
                if (pitch>ramp) ramp=pitch,steep=deck;
            }
            auto prev=deck->s0;
            for (double s:deck->piers) {
                ++piers;
                CHECK(s-prev<=town::kPierSpacing+.01);
                prev=s;
                const auto p=path.at(s);
                const auto h=path.height(s);
                const auto height=h-land.groundBeforeRoadCuts(p);
                highest=std::max(highest,height);
                tall+=height>30.;
                if (height>peak && deck->s0>=40. && deck->s1+40.<path.arc.back()) {
                    peak=height;
                    best=deck;
                }
                for (double offset:{-12.,0.,12.}) {
                    const auto q=path.at(s,offset);
                    clearance=std::min(clearance,h-land.groundBeforeRoadCuts(q));
                }
            }
        }
    }

    void inspect() {
        const auto& net=plan.roads();
        std::map<std::size_t,std::vector<const town::Viaduct*>> structures;
        for (const auto& deck:net.viaducts) structures[deck.road].push_back(&deck);
        for (std::size_t i=0;i<net.roads.size();++i) {
            const auto& r=net.roads[i];
            if (!r.continental || r.town>=0 || r.kind!=town::RoadKind::Highway || !r.grade || r.slip) continue;
            route(r,structures[i]);
        }
        const auto& f=plan.frame();
        MESSAGE("seed "<<f.worldSeed<<" region "<<f.id<<" province "<<f.province.x<<","<<f.province.y
                <<" highways "<<roads<<" km "<<total*.001<<" spans "<<spans<<" on "<<piers<<" piers"
                <<" km elevated "<<elevated*.001<<" longest "<<longest<<" highest "<<highest
                <<" over 30m "<<tall<<" min shoulder gap "<<clearance
                <<" max cut "<<deepest<<" fill "<<fill<<" grade "<<grade<<" steepest ramp "<<ramp);
        CHECK(edgeJump<.3);
        CHECK(ramp<.1201);
        CHECK(clearance>town::kDeckDepth);
    }
};

inline void shafts(const town::Plan& plan,const town::Viaduct& deck) {
    const auto& road=plan.roads().roads[deck.road];
    const auto& land=plan.island();
    const Route path(road);
    double height=0.,s=0.;
    for (double at:deck.piers) {
        const double drop=path.height(at)-land.ground(path.at(at));
        if (drop>height) { height=drop; s=at; }
    }
    CAPTURE(deck.road); CAPTURE(height); CAPTURE(s);
    REQUIRE(height>12.);
    const auto p=path.at(s);

    const auto i=std::size_t(std::lower_bound(path.arc.begin(),path.arc.end(),s)-path.arc.begin());
    REQUIRE(i>0);
    REQUIRE(i<path.arc.size());
    const auto along=glm::normalize(road.pts[i]-road.pts[i-1]);
    const P side(-along.y,along.x);
    std::vector<glm::vec3> collision;
    for (int lod:{-1,0,1,2}) {
        CAPTURE(lod);
        std::vector<Vertex> mesh;
        // A fork can belong to the neighbouring cell, up to 15 m
        // from the bearing line. Collect all possible owners.
        cells(p,17.,[&](grid::CellCoord cell) {
            std::vector<Vertex> part;
            if (lod<0) gen::addViaductColliders(part,plan,cell);
            else gen::addViaducts(part,plan,cell,lod);
            if (part.empty()) return;
            mesh_checks::checkValid(part,.3f);
            const auto o=grid::cellOrigin(cell)-p;
            for (auto v:part) {
                v.pos+=glm::vec3(o.x,0.f,o.y);
                mesh.push_back(v);
            }
        });
        std::vector<glm::vec3> bearings;
        for (const auto& v:mesh) if (v.material==std::uint32_t(Material::Rubber)) bearings.push_back(v.pos);
        if (lod<0) collision=bearings;
        else if (lod<2) CHECK(bool(bearings==collision));
        else CHECK(bearings.empty());
        if (lod<2) for (double beam:{-9.5,-3.5,3.5,9.5}) {
            CAPTURE(beam);
            int seats=0;
            const auto upper=path.height(s)-town::kDeckDepth;
            for (auto v:bearings) {
                const auto d=P(v.x,v.z)-side*beam;
                if (std::abs(glm::dot(d,along))>.7 || std::abs(glm::dot(d,side))>.56) continue;
                CHECK(v.y>upper-.31);
                CHECK(v.y<upper);
                ++seats;
            }
            CHECK(seats>=12);
        }
        gen::TerrainProbe terrain(land);
        for (double offset:{-6.5,6.5}) {
            const auto near=[&](P v) {
                return std::abs(glm::dot(v,along))<21. && std::abs(glm::dot(v,side)-offset)<6.4;
            };
            double foot=1.e7;
            for (const auto& v:mesh)
                if (near(P(v.pos.x,v.pos.z))) foot=std::min(foot,double(v.pos.y));
            std::set<std::pair<float,float>> corners;
            for (auto& v:mesh) {
                const auto q=P(v.pos.x,v.pos.z);
                if (std::abs(v.pos.y-foot)>.01 || !near(q)) continue;
                const auto at=p+q;
                CHECK(land.ground(at)>foot);
                CHECK(terrain.height(at)>foot);
                corners.emplace(v.pos.x,v.pos.z);
            }
            CHECK(corners.size()>=(lod==2 ? 4u : 8u));
        }
    }
}

inline void bearings(const town::Plan& plan,const town::Viaduct& deck) {
    const Route path(plan.roads().roads[deck.road]);
    road_mesh_test::RoadMeshes roads{plan,true,{}};
    for (double station:{deck.s0,deck.s1}) {
        CAPTURE(deck.road); CAPTURE(station);
        phys::World world;
        cells(path.at(station),48.,[&](grid::CellCoord cell){world.addStatic(gen::cellColliders(plan,cell));});
        world.step();
        for (double direction:{-1.,1.}) {
            const auto lane=[&](double s) { return path.at(s,6.75*direction); };
            const auto start=station-26.*direction;
            const auto origin=lane(start);
            const auto axis=glm::normalize(lane(start+direction)-origin);
            phys::Vehicle car(world,gen::carSpec(gen::Model::Sedan),
                              {origin.x,path.height(start)+.18,origin.y},float(std::atan2(axis.x,axis.y)));
            double progress=-26.,error=0.;
            int loss=0,air=0;
            for (int k=0;k<730 && progress<20.;++k) {
                const auto p=car.precisePosition();
                const P position(p.x,p.z);
                progress=glm::dot(position-origin,axis)-26.;
                const auto s=station+direction*progress;
                const auto target=lane(s+7.*direction)-position;
                const auto forward=car.body(1.f)[2];
                const auto delta=std::remainder(std::atan2(target.x,target.y)-
                    std::atan2(double(forward.x),double(forward.z)),6.283185307179586);
                const auto turn=float(std::clamp(-1.6*delta,-1.,1.));
                car.drive({.throttle=car.forwardSpeed()<16.f ? .75f : 0.f,.steer=turn},phys::World::kStep);
                world.step();
                car.afterStep();
                if (std::abs(progress)<16.) {
                    error=std::max(error,glm::distance(lane(s),position));
                    air=car.wheelsOnGround()<2 ? air+1 : 0;
                    loss=std::max(loss,air);
                }
            }
            CAPTURE(direction);
            CHECK(progress>=20.);
            CHECK(error<1.2);
            CHECK(loss<3);
        }
        for (double lane:{-6.75,-3.25,3.25,6.75}) {
            CAPTURE(lane);
            double previous=0.;
            for (double ds=-15.;ds<=15.;ds+=.25) {
                CAPTURE(ds);
                const auto s=station+ds;
                const auto p=path.at(s,lane);
                const auto h=path.height(s);
                const auto floor=world.groundBelow(p.x,p.y,h+1.5,h-3.);
                CAPTURE(p.x); CAPTURE(p.y); CAPTURE(h); CAPTURE(floor);
                REQUIRE(std::abs(floor-h)<.21);
                if (ds>-15.) REQUIRE(std::abs(floor-previous)<.115);
                previous=floor;
                REQUIRE(roads.covered(p,Material::Asphalt));
                CAPTURE(roads.top);
                REQUIRE(std::abs(roads.top-h)<.4);
            }
        }
    }
}

}

TEST_CASE("streaming highways cross valleys on supported decks with four continuous traffic lanes"
          * doctest::test_suite("full")) {
    const auto* count=std::getenv("TOWN_VALLEY_SURVEY");
    const int n=count ? std::clamp(std::atoi(count),1,12) : 1;
    for (int i=0;i<n;++i) {
        const auto seed=i<4 ? 42u : i<8 ? 7u : 29032u;
        const auto chart=town::planet(seed)[unsigned(i)%2];
        auto f=town::province::startingWindow(chart);
        if (i%4>=2) f=town::province::window(chart,f.province+town::province::Key{2,-1});
        CAPTURE(seed); CAPTURE(i);
        const town::Plan plan(f);
        viaduct_test::Survey survey{plan};
        survey.inspect();
        REQUIRE(survey.best);
        viaduct_test::shafts(plan,*survey.best);
        viaduct_test::bearings(plan,*survey.best);
        if (survey.steep && survey.steep!=survey.best) viaduct_test::bearings(plan,*survey.steep);
    }
}
