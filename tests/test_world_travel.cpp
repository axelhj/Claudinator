#include "camera.hpp"
#include "region_cache.hpp"
#include "stream_fixture.hpp"
#include "survey.hpp"
#include "region_timing.hpp"
#include "region_launch.hpp"

#include <algorithm>
#include <chrono>
#include <future>
#include <thread>

#include <doctest.h>

TEST_CASE("airport return tickets reuse only the two latest layouts for the correct seed") {
    RegionCache cache;
    const auto load=[](const town::RegionFrame&) -> std::shared_ptr<const WorldContent> {
        return std::make_shared<stream_test::Content>(32);
    };
    const auto world=town::catalogue(42);
    const auto home=cache.get(world.front(),load);
    const std::weak_ptr<const WorldContent> desert=cache.get(world.back(),load);
    CHECK_FALSE(desert.expired());
    CHECK(home==cache.get(world.front(),load));
    CHECK_FALSE(desert.expired());
    CHECK(home!=cache.get(town::catalogue(43).front(),load));
    CHECK(desert.expired());
    CHECK(home==cache.get(world.front(),load));
    auto changed=world.front();
    ++changed.terrainSeed;
    CHECK(home!=cache.get(changed,load));
}

TEST_CASE("a cold map request leaves both the game and previously loaded geography accessible") {
    RegionCache cache;
    const auto world=town::planet(42);
    const auto load=[](const town::RegionFrame&) -> std::shared_ptr<const WorldContent> {
        return std::make_shared<stream_test::Content>(32);
    };
    const auto current=cache.get(world.front(),load);
    static std::promise<void> started,finish;
    started={}; finish={};
    const auto wait=[](const town::RegionFrame&) -> std::shared_ptr<const WorldContent> {
        started.set_value();
        finish.get_future().wait();
        return std::make_shared<stream_test::Content>(32);
    };
    cache.prefetch(world.back(),wait);
    started.get_future().wait();
    auto probe=std::async(std::launch::async,[&] {
        return cache.find(world.front())==current && !cache.find(world.back());
    });
    const auto state=probe.wait_for(std::chrono::seconds(2));
    finish.set_value();
    CHECK(state==std::future_status::ready);
    CHECK(probe.get());
    const auto dest=cache.get(world.back(),load);
    CHECK(cache.find(world.back())==dest);
    CHECK(cache.find(world.front())==current);
    CHECK_FALSE(cache.find(town::planet(43).back()));
}

TEST_CASE("choosing another destination preempts a speculative survey without publishing it") {
    RegionCache cache;
    const auto world=town::planet(51);
    const auto load=[](const town::RegionFrame&) -> std::shared_ptr<const WorldContent> {
        return std::make_shared<stream_test::Content>(32);
    };
    const auto live=cache.get(world.front(),load);
    static std::promise<void> started,finish;
    started={}; finish={};
    const auto wait=[](const town::RegionFrame&) -> std::shared_ptr<const WorldContent> {
        started.set_value();
        finish.get_future().wait();
        return std::make_shared<stream_test::Content>(32);
    };
    const auto speculative=cache.prefetch(world[3],wait);
    started.get_future().wait();
    CHECK(cache.prefetch(world[3],load)==speculative);
    CHECK_FALSE(cache.prefetch(world[6],load));
    CHECK_FALSE(speculative->cancelled());
    CHECK_FALSE(cache.prefetch(world[6],load,true));
    CHECK(speculative->cancelled());
    finish.set_value();
    stream_test::until([&]{
        cache.prefetch(world[6],load,true);
        return bool(cache.find(world[6]));
    });
    CHECK(cache.find(world.front())==live);
    CHECK_FALSE(cache.find(world[3]));
    CHECK(cache.get(world[6],load)==cache.find(world[6]));
}

TEST_CASE("cancelled surveys discard farm work and never publish a partial plan") {
    town::Survey survey;
    survey.advance(town::Survey::Phase::Tracks);
    survey.cancel();
    const auto frame=town::planet(42)[0];
    const town::Plan small(frame,town::Showcase::Farms);
    CHECK(town::buildTracks(small,&survey).empty());
    CHECK_THROWS_AS(town::Plan(frame,{},&survey),town::Survey::Aborted);
    CHECK(survey.phase()==town::Survey::Phase::Tracks);
}

TEST_CASE("indexed roads and terminal clearances match a full survey of each location") {
    const auto& plan=plan42();
    const auto& net=plan.roads();
    const auto inspect=[&](glm::dvec2 p,double margin) {
        const auto lo=p-margin,hi=p+margin;
        const auto near=plan.roadsNear(lo,hi);
        std::size_t next=0;
        for (std::size_t i=0;i<net.roads.size();++i) {
            if (i<net.bounds.size()) {
                const auto& b=net.bounds[i];
                if (b.lo.x>hi.x || b.hi.x<lo.x || b.lo.y>hi.y || b.hi.y<lo.y) continue;
            }
            const auto& road=net.roads[i];
            for (std::size_t k=1;k<road.pts.size();++k) {
                const auto a=glm::min(road.pts[k-1],road.pts[k]),b=glm::max(road.pts[k-1],road.pts[k]);
                if (a.x>hi.x || a.y>hi.y || b.x<lo.x || b.y<lo.y) continue;
                REQUIRE(next<near.roads.size());
                CHECK(near.roads[next].road==&road);
                CHECK(near.roads[next].seedId==i);
                ++next;
                break;
            }
        }
        for (;next<near.roads.size();++next) CHECK(near.roads[next].seedId>=net.roads.size());
    };
    for (std::size_t i=0;i<net.roads.size();i+=std::max<std::size_t>(1,net.roads.size()/72)) {
        const auto& road=net.roads[i];
        if (!road.pts.empty()) inspect(road.pts[road.pts.size()/2],(i%4)*85.);
    }
    const auto site=[&](glm::dvec2 p) {
        for (double m:{0.,35.,425.,800.,1425.}) {
            CHECK(plan.onAirfield(p,m)==std::any_of(plan.airfields().begin(),plan.airfields().end(),
                  [&](const auto& a){return a.covers(p,m);}));
            CHECK(plan.onHarbour(p,m)==std::any_of(plan.harbours().begin(),plan.harbours().end(),
                  [&](const auto& h){return h.covers(p,m);}));
        }
    };
    for (const auto& a:plan.airfields()) {
        site(a.centre);
        site(a.centre+glm::dvec2(a.length*.52,210.));
    }
    for (const auto& h:plan.harbours()) {
        site(h.shore);
        site(h.shore-glm::dvec2(260.,h.halfWidth));
    }
}

TEST_CASE("streamed fields see exactly the tracks in a local box in farm order") {
    const auto& plan=plan42();
    const auto& tracks=plan.tracks();
    REQUIRE(!tracks.empty());
    for (std::size_t i=0;i<tracks.size();i+=std::max<std::size_t>(1,tracks.size()/73)) {
        const auto& t=tracks[i];
        const auto centre=t.pts[t.pts.size()/2];
        for (const double side:{0.,4.,96.,224.,4096.}) {
            const auto p=centre+glm::dvec2(.39*side,-.23*side);
            const auto lo=p-side,hi=p+side;
            const auto nearby=plan.tracksIn(lo,hi);
            std::size_t next=0;
            for (const auto& candidate:tracks) {
                if (candidate.hi.x<lo.x || candidate.hi.y<lo.y || candidate.lo.x>hi.x || candidate.lo.y>hi.y) continue;
                REQUIRE(next<nearby.size());
                CHECK(&nearby[next++].get()==&candidate);
            }
            CHECK(next==nearby.size());
            CHECK(plan.trackDistance(p,side)==town::trackDistance(tracks,p,side));
        }
    }
}

TEST_CASE("free map travel carries clearance from the departing chart") {
    terrain::Island mountain(42),valley(43);
    mountain.setGroundProfile([](std::uint64_t,glm::dvec2){return 2400.;});
    valley.setGroundProfile([](std::uint64_t,glm::dvec2){return 240.;});
    Camera camera;
    camera.place({0,2430,0});
    camera.mapJump({123,456},mountain,valley);
    CHECK(camera.precisePosition()==glm::dvec3(123,270,456));
    camera.place({123,239,456});
    camera.mapJump({0,0},valley,mountain);
    CHECK(camera.precisePosition().y==2402.);
}
