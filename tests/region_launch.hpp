#pragma once

#include "air_travel.hpp"
#include "missions/generate.hpp"
#include "weapons.hpp"
#include "province_atlas.hpp"
#include "region_cache.hpp"
#include "stream_fixture.hpp"
#include <chrono>
#include <thread>
#include <doctest.h>

namespace regional_launch {
using namespace town::province;

TEST_CASE("regional planning selects one, two or four detailed tiles at a landing") {
    const auto chart=town::planet(42)[0];
    CHECK(regionSide*span==1310720.);
    for (int i=-37;i<=37;++i) {
        const Key key{i,-i};
        const auto group=regionOf(key);
        CHECK(glm::all(glm::lessThanEqual(glm::abs(group*regionSide-key),Key(2))));
        for (int x=-1;x<=1;++x) for (int y=-1;y<=1;++y) {
            const Point p=centre(key)+Point(x,y)*(.5*span-2000.);
            const auto frame=around(chart,p);
            const auto size=last(frame)-first(frame)+1;
            CHECK(size.x*size.y==(1+std::abs(x))*(1+std::abs(y)));
            CHECK(covers(frame,p,31999.));
            CHECK_FALSE(leaving(frame,p,18500.));
            CHECK(localDestination(frame,{chart.id,p}));
            CHECK_FALSE(localDestination(frame,{chart.id+1,p}));
            const auto next=Point(upper(frame).x-24000.,p.y);
            CHECK(leaving(frame,next,18500.));
            CHECK_FALSE(leaving(frame,next));
            const auto crossing=next+Point(16000.,0.);
            CHECK(leaving(frame,crossing));
            const auto incoming=around(frame,next);
            CHECK_FALSE(leaving(incoming,crossing));
            CHECK_FALSE(leaving(incoming,crossing+Point(16500.,0.)));
        }
    }
}

TEST_CASE("regional planning keeps different neighbourhoods separate in the return cache") {
    RegionCache cache;
    const auto load=[](const town::RegionFrame&) -> std::shared_ptr<const WorldContent> {
        return std::make_shared<stream_test::Content>(32);
    };
    const auto frame=startingWindow(town::planet(42)[0]);
    const auto c=centre(frame.province);
    const auto west=around(frame,c-Point(span*.48,0.)),east=around(frame,c+Point(span*.48,0.));
    const auto a=cache.get(west,load);
    CHECK_FALSE(cache.find(east));
    const auto b=cache.get(east,load);
    CHECK(a!=b);
    CHECK(cache.get(west,load)==a);
    CHECK(cache.find(east)==b);
    CHECK_FALSE(cache.find(around(frame,c)));
    CHECK_FALSE(cache.find(frame));
}

TEST_CASE("continental surveying preserves airports, town rings and road and rail seams") {
    const auto frame=startingWindow(town::planet(42)[0]);
    const auto land=terrainBase(frame);
    const auto cached=std::make_shared<Continent>(frame);
    CHECK_FALSE(cached->matches(town::planet(43)[0]));
    CHECK_FALSE(cached->matches(town::planet(42)[1]));
    CHECK_FALSE(cached->lookup(Key(Continent::radius+1)));
    std::vector<town::Airfield> fields,again;
    const auto areas=windowSurvey(land,frame,fields);
    using namespace std::chrono;
    const auto deadline=steady_clock::now()+seconds(20);
    const auto ready=[&]{return std::all_of(areas.begin(),areas.end(),
                                            [&](auto& a){return bool(cached->lookup(a.key));});};
    while (!ready() && steady_clock::now()<deadline) std::this_thread::sleep_for(milliseconds(2));
    REQUIRE(ready());
    const auto fromCache=windowSurvey(land,frame,again,cached.get());
    REQUIRE(areas.size()==fromCache.size());
    REQUIRE_FALSE(fields.empty());
    REQUIRE(fields.size()==again.size());
    for (std::size_t i=0;i<fields.size();++i) {
        CHECK(fields[i].gate()==again[i].gate());
        CHECK(fields[i].height==again[i].height);
        CHECK(fields[i].along==again[i].along);
    }
    for (std::size_t i=0;i<areas.size();++i) {
        const auto& a=areas[i];
        const auto& b=fromCache[i];
        CHECK(a.key==b.key);
        CHECK(a.airfields==b.airfields);
        REQUIRE(a.outlets.size()==b.outlets.size());
        for (std::size_t j=0;j<a.outlets.size();++j) {
            CHECK(a.outlets[j].at==b.outlets[j].at);
            CHECK(a.outlets[j].outward==b.outlets[j].outward);
            CHECK(a.outlets[j].rail==b.outlets[j].rail);
            CHECK(a.outlets[j].highway==b.outlets[j].highway);
        }
        REQUIRE(a.settlements.size()==b.settlements.size());
        for (std::size_t j=0;j<a.settlements.size();++j) {
            const auto& t=a.settlements[j];
            const auto& other=b.settlements[j];
            CHECK(t.centre==other.centre);
            CHECK(t.population==other.population);
            CHECK(t.bypass.inner==other.bypass.inner);
            CHECK(t.bypass.outer==other.bypass.outer);
            CHECK(t.bypass.industrialBearing==other.bypass.industrialBearing);
        }
    }
    const town::atlas::Camera camera{centre(frame.province),340.};
    const auto a=AtlasSheet::make(frame,camera,{1350.,730.});
    const auto b=AtlasSheet::make(frame,camera,{1350.,730.},cached);
    REQUIRE(a.symbols.size()==b.symbols.size());
    REQUIRE(a.cities.size()==b.cities.size());
    for (std::size_t i=0;i<a.symbols.size();++i) {
        CHECK(a.symbols[i].position==b.symbols[i].position);
        CHECK(a.symbols[i].rank==b.symbols[i].rank);
    }
    for (std::size_t i=0;i<a.cities.size();++i) {
        CHECK(a.cities[i].position==b.cities[i].position);
        CHECK(a.cities[i].population==b.cities[i].population);
    }
}

TEST_CASE("compact arrival windows retain the starting city and civil ticket desk") {
    for (const auto& chart:town::planet(42)) {
        const auto frame=startingArea(chart);
        CAPTURE(frame.id);
        CHECK(frame.province==startingWindow(chart).province);
        const town::Plan plan(frame);
        REQUIRE_FALSE(plan.towns().empty());
        CHECK(cell(plan.startCentre())==frame.province);
        CHECK_FALSE(leaving(frame,plan.startCentre()));
        const auto gate=town::travel::arrival(plan,0,true);
        REQUIRE(gate);
        CHECK_FALSE(leaving(frame,Point(gate->at.x,gate->at.z)));
    }
}

TEST_CASE("the compact home district preserves spawn, gateway and mission availability") {
    const auto frame=town::planet(42)[0];
    const town::Plan compact(startingArea(frame));
    const auto kiosk=town::travel::arrival(compact,0,true);
    const auto start=weapons::starter(compact);
    REQUIRE(kiosk);
    REQUIRE(start);
    CHECK(missions::generateMissions(compact).size()==missions::kMissions);
    CHECK_FALSE(compact.studios().empty());
    CHECK_FALSE(compact.showrooms().empty());
    CHECK_FALSE(compact.railway().empty());
    const town::Plan reference(startingWindow(frame));
    CHECK(compact.startCentre()==reference.startCentre());
    const auto fullStart=weapons::starter(reference);
    REQUIRE(fullStart);
    CHECK(start->spawn==fullStart->spawn);
    const auto fullKiosk=town::travel::arrival(reference,0,true);
    REQUIRE(fullKiosk);
    CHECK(kiosk->at==fullKiosk->at);
}

}
