#include "minimap_range.hpp"
#include "world_atlas.hpp"
#include "map_passes.hpp"
#include "map_places.hpp"
#include "shared_plan.hpp"

#include <doctest.h>

TEST_CASE("regional map: only clicking on a visible triangle requests its gate") {
    using town::mapTriangle;
    CHECK(mapTriangle({6.,4.},12.));
    CHECK_FALSE(mapTriangle({6.,0.},12.));
    for (double size:{5.,9.,12.}) {
        CHECK(mapTriangle({0,0},size));
        CHECK(mapTriangle({-.6*size,.5*size},size));
        CHECK(mapTriangle({0,-size},size));
        CHECK_FALSE(mapTriangle({.6*size,-.5*size},size));
        CHECK_FALSE(mapTriangle({-.6*size,-.5*size},size));
        CHECK_FALSE(mapTriangle({0,.5*size+1.},size));
    }
}

TEST_CASE("minimap: hover, vertical flight and drift keep nearby streets in view") {
    for (bool metro : {false,true}) {
        CHECK(hud::flightRange({0,0,0},metro)==200.f);
        CHECK(hud::flightRange({0,-100,0},metro)==200.f);
        CHECK(hud::flightRange({1,30,-2},metro)==200.f);
        CHECK(hud::flightRange({-6,0,8},metro)==340.f);
        CHECK(hud::flightRange({0,10,30},metro)==740.f);
        CHECK(hud::flightRange({60,0,0},metro)==1340.f);
        CHECK(hud::flightRange({0,0,500},metro)==(metro ? 9000.f : 5000.f));
    }
}

TEST_CASE("minimap: smooth zoom returns to street scale at different frame rates") {
    for (int fps : {30,60,144}) {
        float range=9000.f;
        for (int i=0;i<2*fps;++i) {
            const float next=hud::smoothRange(range,200.f,1.f/fps);
            CHECK(next<range);
            CHECK(next>=200.f);
            if (i==fps-1) CHECK(next==doctest::Approx(hud::smoothRange(9000.f,200.f,1.f)));
            range=next;
        }
        CHECK(range<204.f);
        CHECK(hud::smoothRange(range,9000.f,0.f)==range);
        const float wider=hud::smoothRange(range,9000.f,1.f/fps);
        CHECK(wider>range);
        CHECK(wider<300.f);
    }
}

TEST_CASE("world atlas gives the ninth coast its own chart and rejects the outer margin") {
    using namespace town;
    const auto frames=planet(42);
    REQUIRE(frames.size()==9);
    CHECK(frames[7].desert());
    CHECK(frames[8].jungle());
    CHECK_FALSE(frames[8].desert());
    const double half=.5*kChartSpan;
    for (const auto& f:frames) {
        CHECK(atlas::onSheet(f.origin));
        CHECK(atlas::onSheet(f.origin-glm::dvec2(half)));
        CHECK(atlas::onSheet(f.origin+glm::dvec2(half-.01)));
        CHECK(locate(frames[0],f.origin).region==f.id);
        CHECK(locate(f,glm::dvec2(3.*kChartSpan,-6.*kChartSpan)).region==f.id);
    }
    for (int i=0;i<2;++i) {
        auto p=glm::dvec2(0.);
        p[i]=-half-.01;
        CHECK_FALSE(atlas::onSheet(p));
        p[i]=5.*half;
        CHECK_FALSE(atlas::onSheet(p));
    }
    CHECK(locate(frames[7],{half,0}).region==8);
    CHECK(locate(frames[8],{0,half}).region==2);
}

TEST_CASE("world atlas keeps all airport centres on screen and selectable from every region") {
    for (unsigned seed=0;seed<80;++seed) {
        const auto frames=town::planet(seed);
        for (auto size:{glm::dvec2(1280,720),glm::dvec2(960,720),glm::dvec2(720,960),glm::dvec2(2560,1080)}) {
            const town::atlas::Projection map(frames,size);
            for (const auto& frame:frames) {
                CAPTURE(seed); CAPTURE(frame.id);
                const auto p=map.centre[frame.id];
                CHECK(p.x>map.radius);
                CHECK(p.x<size.x-map.radius);
                CHECK(p.y>map.radius);
                CHECK(p.y+map.radius<size.y*.89);
                CHECK(map.hit(p)==frame.id);
                CHECK(map.hit(p+glm::dvec2(0.,map.radius*.824))==frame.id);
            }
            CHECK_FALSE(map.hit({1.,1.}));
        }
    }
}

TEST_CASE("world atlas: a click beside or over a continent centre retains its local destination") {
    using namespace town;
    const auto frames=planet(42);
    for (auto size:{glm::dvec2(1280,720),glm::dvec2(960,720),glm::dvec2(720,960),glm::dvec2(2560,1080)}) {
        const atlas::Projection sheet(frames,size);
        for (const auto& here:frames) {
            atlas::Camera view;
            view.fit(here,size);
            CHECK_FALSE(view.pick(here,size,glm::dvec2(1)-size*.5));
            for (const auto& there:frames) {
                CAPTURE(here.id); CAPTURE(there.id);
                for (auto p:{glm::dvec2(0),{4.,-3.},{-1.,2.},{9.5,0.},{0.,-23.}}) {
                    const auto cursor=sheet.centre[there.id]+p-size*.5;
                    const auto picked=view.pick(here,size,cursor);
                    REQUIRE(picked);
                    CHECK(picked->region==there.id);
                    const auto expected=p*(kChartSpan/(2.*sheet.radius));
                    CHECK(glm::distance(picked->local,expected)<1.e-6);
                    auto zoomed=view;
                    zoomed.zoom(here,size,cursor,18.);
                    const auto close=zoomed.pick(here,size,cursor);
                    REQUIRE(close);
                    CHECK(close->region==there.id);
                    CHECK(glm::distance(close->local,expected)<1.e-6);
                }
            }
        }
    }
}

TEST_CASE("the streamed atlas preserves the shoreline and mountain shading across all climates") {
    using namespace town::atlas;
    for (auto frame:town::planet(42)) {
        frame.streaming=true;
        const auto land=surveyLand(frame);
        int dry=0,wet=0;
        for (int j=0;j<48;++j) for (int i=0;i<48;++i) {
            const auto p=(glm::dvec2(i,j)+.5-24.)*(town::kChartSpan/48.);
            const auto placed=overviewPoint(land,p);
            REQUIRE(placed.shore==land.shore(p));
            if (placed.shore<=0.) { ++wet; continue; }
            ++dry;
            REQUIRE(glm::smoothstep(80.,1600.,placed.height)==glm::smoothstep(80.,1600.,land.ground(p)));
        }
        CHECK(dry>0);
        CHECK(wet>0);
    }
}

TEST_CASE("world atlas samples land and water independently of the active simulation") {
    using namespace town::atlas;
    const auto frames=town::planet(42);
    const auto image=coastlines(frames);
    REQUIRE(image.size()==4*sheet*sheet);
    for (const auto& f:frames) {
        const auto offset=cell(f.id)*pixels;
        int wet=0,dry=0;
        for (int y=0;y<pixels;y+=2) for (int x=0;x<pixels;x+=2) {
            const auto i=4*((offset.y+y)*sheet+offset.x+x);
            if (!image[i+3]) continue;
            if (image[i+2]>image[i+1]) ++wet;
            else ++dry;
        }
        CAPTURE(f.id);
        CHECK(wet>200);
        CHECK(dry>200);
    }
}

TEST_CASE("world map zoom follows a remote target through ocean boundaries to the same street") {
    using namespace town;
    for (auto size:{glm::dvec2(1280,720),glm::dvec2(720,960),glm::dvec2(2560,1080)}) {
        const auto frames=planet(50);
        const atlas::Projection map(frames,size);
        for (const auto& here:frames) for (const auto& there:frames) {
            atlas::Camera view;
            view.mpp=1.95*here.bounds.mapHalf()/size.y;
            CHECK_FALSE(view.detail(here,size));
            CHECK_FALSE(view.full(size));
            view.fit(here,size);
            CHECK(view.full(size));
            const auto city=glm::dvec2(16909.32,-36631.742);
            const auto goal=there.origin-here.origin+city;
            const auto cursor=view.screen(goal);
            CHECK(glm::distance(cursor+size*.5,map.centre[there.id]+city/view.mpp)<1.e-7);
            CHECK_FALSE(view.detail(here,size));
            for (int k=0;k<65;++k) {
                view.zoom(here,size,cursor,1.);
                CHECK_FALSE(view.full(size));
                const auto hit=locate(here,view.at(cursor));
                REQUIRE(hit.region==there.id);
                CHECK(glm::distance(hit.local,city)<1.e-5);
            }
            const auto detail=view.detail(here,size);
            REQUIRE(detail);
            CHECK(detail->region==there.id);
            CHECK(glm::distance(detail->local+cursor*view.mpp,city)<1.e-5);
            view.zoom(here,size,cursor,-90.);
            CHECK(view.mpp==doctest::Approx(view.limit(size)));
            CHECK(glm::distance(view.screen(goal),cursor)<1.e-7);
        }
    }
}

TEST_CASE("world map resolves both sides of ocean seams before choosing local street data") {
    const auto frames=town::planet(42);
    const glm::dvec2 size(1280,720);
    for (const auto& f:frames) for (double k:{-1.,1.}) for (int axis:{0,1}) {
        town::atlas::Camera map;
        map.mpp=1.;
        map.centre[axis]=k*town::kChartSpan*.5;
        CHECK_FALSE(map.detail(f,size));
        auto d=glm::dvec2(0);
        d[axis]=k;
        CHECK(town::locate(f,map.at(-d)).region==f.id);
        CHECK(town::locate(f,map.at(d)).region!=f.id);
        map.centre+=1000.*d;
        REQUIRE(map.detail(f,size));
        CHECK(map.detail(f,size)->region!=f.id);
    }
}

TEST_CASE("mountain pass map: P starts nearby and Shift+P starts high on the road") {
    const auto& plan=planOf(town::planet(42).front());
    town::MapPasses passes(plan);
    REQUIRE_FALSE(passes.all.empty());
    const auto me=plan.startCentre();
    auto* close=passes.cycle(me,false);
    const auto* high=passes.cycle(me,true);
    REQUIRE(close);
    REQUIRE(high);
    for (const auto& pass:passes.all) {
        CHECK(glm::distance(close->at,me)<=glm::distance(pass.at,me));
        CHECK(high->high>=pass.high);
        CHECK(pass.metres>400.);
        CHECK(pass.radius<pass.metres);
        CHECK(plan.roadHasAccess(pass.road));
        const auto& road=plan.roads().roads[pass.road];
        CHECK(town::mountainRoad(road));
        CHECK(road.pts[road.pts.size()/2]==pass.at);
        CHECK(passes.under(pass.at+glm::dvec2(12.,0.),2.)==&pass);
        CHECK_FALSE(passes.under(pass.at,4096.));
    }
    for (std::size_t i=1;i<passes.all.size();++i) {
        auto* next=passes.cycle(me,false);
        REQUIRE(next);
        CHECK(glm::distance(close->at,me)<=glm::distance(next->at,me));
        close=next;
    }
}
