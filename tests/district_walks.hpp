#pragma once

#include "crowd/service_walks.hpp"
#include "crowd/walker.hpp"
#include "gen/parcel_sites.hpp"
#include "gen/driveways.hpp"

#include <doctest.h>

// Walked in local metres for checking the body radius. Real path points
// remain in double precision until the movement reaches a physics cell.
namespace service_checks {
using namespace gen;

struct Route {
    town::Plot lot;
    Placement a,b;

    glm::vec2 local(glm::dvec2 p) const {
        return glm::vec2(glm::dot(p-lot.centre,lot.right()),glm::dot(p-lot.centre,lot.front));
    }
    float clearance(glm::dvec2 p) const {
        const auto q=local(p);
        auto d=std::min(parcel::distance(a.footprint,a.outline,q),parcel::distance(b.footprint,b.outline,-q));
        if (armoury::fits(a)) {
            const glm::vec2 half(armoury::halfRun,.5f*armoury::width);
            const glm::vec2 centre(0,a.footprint.min.y-half.y);
            d=std::min(d,glm::length(glm::max(glm::abs(q-centre)-half,glm::vec2(0))));
            const auto sign=glm::abs(q-glm::vec2(2.55f,a.footprint.max.y+.79f));
            d=std::min(d,glm::length(glm::max(sign-glm::vec2(.084f,.81f),glm::vec2(0))));
        }
        return d;
    }
};

inline Route example(int tilt) {
    Route r;
    auto& p=r.lot;
    p.centre={120.,82.};
    p.front={.6,.8};
    p.hood=1;
    p.verge=1.65f;
    p.size={tilt%2 ? 22.8 : 35.,tilt%3 ? 30.4 : 38.};
    p.seed=42+tilt;
    p.rowFloors=5;
    p.outline={town::Profile::Court,std::uint8_t(tilt)};
    const town::Neighbourhood hood;
    const town::PlotRef ref{&p,&hood,-2};
    r.a=parcel::wing(ref,{},true);
    r.b=parcel::wing(ref,{},false);
    r.a.base=r.b.base=12.f;
    r.a.footing=r.b.footing=11.4f;
    return r;
}

} // namespace service_checks

TEST_CASE("passages: a walker leaves a wide pavement and clears both wings, rails and signs") {
    using namespace crowd;
    float gap=1e6f,throat=1e6f;
    for (int tilt=0;tilt<32;++tilt) {
        CAPTURE(tilt);
        auto home=service_checks::example(tilt);
        const auto& p=home.lot;
        CHECK(gen::armoury::fits(home.a)==(tilt>=16));
        for (int hand:{-1,1}) {
            const auto pts=service::path(p,hand,home.a,home.b);
            REQUIRE(pts.size()>=4);
            traffic::Lanes graph;
            graph.lanes.resize(3);
            auto& lane=graph.lanes[1];
            lane.pts=pts;
            lane.next={2};
            lane.halfWidth=service::walkWidth(home.a);
            traffic::measure(lane);
            CHECK(lane.length()>p.size.x+.5*p.size.y);
            auto& least=home.a.outline.curved() ? throat : gap;
            for (double s=0;s<lane.length();s+=.13) least=std::min(least,home.clearance(lane.point(s)));
            // A large initial lateral offset has to narrow for the turn.
            auto& in=graph.lanes[0];
            in.pts={pts.front()+p.front*3.1,pts.front()};
            in.next={1};
            in.halfWidth=3.45;
            in.link=true;
            traffic::measure(in);
            auto& out=graph.lanes[2];
            out.pts={pts.back(),pts.back()+p.front*3.1};
            out.link=true;
            traffic::measure(out);
            for (int seed:{42,101}) {
                Walker w(graph,0,1.8,seed);
                Threats t;
                int contacts=0;
                t.blocked=[&](glm::vec2 at){
                    if (home.clearance(at)>.42f) return false;
                    ++contacts;
                    return true;
                };
                for (int n=0;n<2400 && w.lane()!=2;++n) w.update(t,1.f/30.f);
                CHECK(w.lane()==2);
                CHECK(contacts==0);
            }
        }
        ++home.b.plot;
        CHECK(service::path(p,-1,home.a,home.b).empty());
        home.b=home.a;
        CHECK(service::path(p,1,home.a,home.b).empty());
    }
    MESSAGE("minimum centreline clearance to house, stair rail or sign ",gap," m");
    CHECK(gap>1.05f);
    CHECK(throat>.508f);
    CHECK(throat<.54f);
}

TEST_CASE("passages: the entrance requires both gates on one continuous kerb") {
    const auto lot=service_checks::example(18).lot;
    traffic::Lanes walk;
    walk.lanes.resize(1);
    auto& l=walk.lanes.front();
    l.roadSide=1;
    l.halfWidth=1.2;
    const auto at=lot.centre+lot.front*(lot.size.y*.5+lot.verge+l.halfWidth);
    const auto d=lot.right()*21.;
    l.pts={at+d,at-d};
    traffic::measure(l);
    walk.byCell[grid::key(grid::cellAt(at.x,at.y))]={0};
    const auto g=crowd::service::gates(walk,lot);
    REQUIRE(g);
    CHECK(g->enter<g->leave);
    CHECK(g->side==1);
    CHECK(g->lane==0);
    l.pts.back()=at-lot.right()*8.;
    traffic::measure(l);
    CHECK_FALSE(crowd::service::gates(walk,lot));
    l.pts={at+d+lot.front*6.,at-d+lot.front*6.};
    traffic::measure(l);
    CHECK_FALSE(crowd::service::gates(walk,lot));
    l.pts={at-d,at+d};
    traffic::measure(l);
    CHECK_FALSE(crowd::service::gates(walk,lot));
    std::reverse(l.pts.begin(),l.pts.end());
    l.link=true;
    CHECK_FALSE(crowd::service::gates(walk,lot));
}

TEST_CASE("passages: both entrances connect to one kerb in an occupied urban district" * doctest::test_suite("full")) {
    using namespace town;
    const auto& plan=planOf(planet(42).front());
    int passages=0,staircases=0;
    for (const auto& city:plan.metro().metros()) {
        const auto tile=plan.layout(layoutAt(city.centre));
        REQUIRE(tile);
        const auto centre=layoutCentre(tile->cell);
        const auto roads=plan.roadsNear(centre-.5*kLayoutSize,centre+.5*kLayoutSize);
        const auto walks=crowd::buildSidewalks(plan,&roads);
        for (std::size_t k=0;k<walks.lanes.size();++k) {
            const auto& l=walks.lanes[k];
            if (l.link || (l.halfWidth!=crowd::service::kHalfWidth &&
                           l.halfWidth!=crowd::service::kSingleFile)) continue;
            const auto at=l.point(.5*l.length());
            const auto found=std::find_if(tile->plots.begin(),tile->plots.end(),[&](const auto& p) {
                return p.outline.shape==Profile::Court && p.boundary().contains(at);
            });
            REQUIRE(found!=tile->plots.end());
            const auto sites=gen::planCell(plan,grid::cellAt(found->centre.x,found->centre.y));
            const auto plot=-int(found-tile->plots.begin())-2;
            auto front=std::find_if(sites.begin(),sites.end(),[&](const auto& p){return p.plot==plot;});
            REQUIRE(front!=sites.end());
            REQUIRE(front+1!=sites.end());
            const service_checks::Route home{*found,*front,*(front+1)};
            CHECK(home.a.outline.shape==Profile::StreetWing);
            CHECK(home.b.outline.shape==Profile::RearWing);
            CHECK(home.b.plot==home.a.plot);
            staircases+=gen::armoury::fits(home.a);
            ++passages;
            REQUIRE(l.next.size()==1);
            const auto& exit=walks.lanes.at(l.next.front());
            REQUIRE(exit.link);
            REQUIRE(exit.next.size()==1);
            const auto& onward=walks.lanes.at(exit.next.front());
            REQUIRE_FALSE(onward.link);
            CHECK(onward.roadSide!=0.f);
            const auto entrance=std::find_if(walks.lanes.begin(),walks.lanes.end(),[&](const auto& link){
                return link.link && link.next.size()==1 && link.next[0]==int(k);
            });
            REQUIRE(entrance!=walks.lanes.end());
            CHECK(glm::length(entrance->pts.back()-l.pts.front())<.005);
            CHECK(glm::length(exit.pts.front()-l.pts.back())<.005);
            for (const auto& path:{&*entrance,&l,&exit}) {
                float nearest=1000.f;
                for (double s=0;s<path->length();s+=.12)
                    nearest=std::min(nearest,home.clearance(path->point(s)));
                const auto room=home.a.outline.curved() ?
                    std::min(1.f,.5f*gen::parcel::alleyWidth(home.a.outline)-.09f) : 1.f;
                CHECK(nearest>room);
            }
        }
        if (passages>=16 && staircases>=5) break;
    }
    MESSAGE("Walkable service paths ",passages,", including ",staircases," basement entrances");
    CHECK(passages>=16);
    CHECK(staircases>=5);
}

TEST_CASE("passages: street furniture leaves the kerb entrances clear across a cell seam" * doctest::test_suite("full")) {
    using namespace gen;
    const auto& plan=planOf(town::planet(42).front());
    const grid::CellCoord cell{-319,282};
    auto home=service_checks::example(17);
    auto& p=home.a;
    p.centre={102.f,-9.f};
    p.forward={0.f,1.f};
    p.walk.verge=1.23f;
    const Driveways access(plan,cell,{p});
    const float gate=float(home.lot.size.x*.5)-parcel::kGateInset;
    std::vector<Plant> items;
    for (float side:{-1.f,1.f}) {
        const auto entrance=p.centre+glm::vec2(side*gate,p.lot.max.y);
        for (float z:{-1.f,.08f,1.25f,2.52f,3.8f}) {
            const auto q=entrance+glm::vec2(-.073f,z);
            CHECK(access.blocked(q,.18f));
            CHECK(access.blocked(q,1.95f,true));
            items.push_back({Model::Mailbox,{q.x,26.f,q.y},0.f,1.12f,glm::vec3(1)});
        }
        const auto outside=entrance+glm::vec2(-side*3.1f,2.f);
        CHECK_FALSE(access.blocked(outside,.65f));
        items.push_back({Model::Lantern,{outside.x,26.f,outside.y},0.f,1.f,glm::vec3(1)});
    }
    access.clear(items);
    REQUIRE(items.size()==2);
    for (const auto& t:items) CHECK(t.model==Model::Lantern);
}

#include "district_bends.hpp"
