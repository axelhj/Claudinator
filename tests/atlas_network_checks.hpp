#pragma once

#include "atlas_passes.hpp"

#include <chrono>
#include <doctest.h>

TEST_CASE("continental chart: keep the shared road and rail gates at each map scale") {
    using namespace town;
    using namespace town::atlas;
    using Point=glm::dvec2;
    const auto frame=province::startingWindow(planet(42)[0]);
    const Point size{1280,720};
    for (Point pixels:{size,Point(3840,2160),Point(768,1366)}) {
        Camera camera{{},kChartSpan/std::max(pixels.x,pixels.y)};
        CHECK(Network::enabled(camera,pixels));
        camera.mpp=kChartSpan/std::min(pixels.x,pixels.y);
        CHECK(Network::enabled(camera,pixels));
        camera.fit(frame,pixels);
        CHECK_FALSE(Network::enabled(camera,pixels));
    }

    auto cache=std::make_shared<Network::Cache>();
    const auto mid=province::centre(frame.province);
    const Camera camera{mid,1560.};
    const auto sheet=Network::make(frame,camera,size,cache);
    CHECK(sheet.covers(camera,size));
    std::array<int,3> counts{};
    for (const auto& line:sheet.lines) {
        ++counts[line.kind];
        CHECK(glm::length(line.a-line.b)>0.);
        CHECK(glm::length(line.a-line.b)<1.415*province::span);
    }
    for (auto count:counts) CHECK(count>0);
    CHECK_FALSE(sheet.areas.empty());

    const auto land=province::terrainBase(frame);
    int roads=0,rails=0;
    for (const auto& outlet:province::survey(land,frame.province).outlets) {
        int road=0,rail=0;
        for (const auto& line:sheet.lines) if (line.a==outlet.at || line.b==outlet.at) {
            if (line.kind==Network::Rail) ++rail;
            else ++road;
        }
        if (road>=2) ++roads;
        if (rail==2) ++rails;
        if (!outlet.rail) CHECK(rail==0);
    }
    CHECK(roads>=2);
    CHECK(rails>=1);
    const auto warm=Network::make(frame,camera,size,cache);
    REQUIRE(warm.lines.size()==sheet.lines.size());
    for (std::size_t i=0;i<sheet.lines.size();++i) {
        CHECK(warm.lines[i].a==sheet.lines[i].a);
        CHECK(warm.lines[i].b==sheet.lines[i].b);
        CHECK(warm.lines[i].kind==sheet.lines[i].kind);
    }
    std::stop_source stop;
    stop.request_stop();
    const auto empty=Network::make(frame,camera,size,cache,{},stop.get_token());
    CHECK(empty.lines.empty());
    CHECK(empty.areas.empty());
}

TEST_CASE("continental chart: lazy scenic markers land on the same road in a new window" * doctest::test_suite("full")) {
    using namespace town;
    using namespace town::atlas;
    auto frame=province::startingWindow(planet(42)[0]);
    const auto origin=province::centre(frame.province);
    const auto work=std::make_shared<Survey>();
    const auto district=province::around(frame,origin);
    const auto passes=ScenicRoutes::survey(district,work);
    REQUIRE_FALSE(passes.empty());
    const Plan wide(frame);
    ScenicRoutes routes;
    routes.include(wide);
    const glm::dvec2 size{1280,720};
    const Camera view{origin,18000.};
    auto marks=routes.visible(frame,view,size);
    CHECK(marks.size()>9);
    for (const auto& pass:passes) {
        const auto found=std::find_if(marks.begin(),marks.end(),[&](const auto& m){return m.at==pass.at;});
        REQUIRE(found!=marks.end());
        const auto& road=wide.roads().roads[found->road];
        CHECK(road.pts[road.pts.size()/2]==pass.at);
        CHECK(wide.roadHasAccess(found->road));
        CHECK(mountainRoad(road));
    }
    const auto offset=glm::dvec2(kChartSpan*kChartSide,0.);
    const auto wrapped=routes.visible(frame,{origin+offset,view.mpp},size);
    REQUIRE(wrapped.size()==marks.size());
    for (std::size_t i=0;i<marks.size();++i) CHECK(wrapped[i].at==marks[i].at+offset);
    work->cancel();
    CHECK(ScenicRoutes::survey(district,work).empty());
}

TEST_CASE("continental chart: survey a whole continent then pan" * doctest::test_suite("benchmark")) {
    using namespace town;
    using namespace town::atlas;
    const auto frame=province::startingWindow(planet(42)[0]);
    auto cache=std::make_shared<Network::Cache>();
    for (double mpp:{16000.,16000.,6200.,1250.}) {
        const auto start=std::chrono::steady_clock::now();
        const auto network=Network::make(frame,{{},mpp},{1280.,720.},cache);
        const auto ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
        std::array<int,3> counts{};
        for (const auto& line:network.lines) ++counts[line.kind];
        MESSAGE("At ",mpp," m/px, roads ",counts[0],", highways ",counts[1],", rail ",counts[2],
                ", scenic candidates ",network.areas.size()," in ",ms," ms");
        for (auto count:counts) CHECK(count>0);
    }
}
