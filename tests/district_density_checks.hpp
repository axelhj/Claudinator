#pragma once

#include "district_field.hpp"
#include "gen/cell.hpp"
#include "parking_sites.hpp"
#include "province_survey.hpp"
#include "shared_plan.hpp"
#include "start_region.hpp"

#include <doctest.h>
#include <algorithm>
#include <array>
#include <cmath>

namespace district_density {

inline bool separated(const town::Plot& a,const town::Plot& b) {
    for (const auto axis:{a.right(),a.front,b.right(),b.front}) {
        const auto radius=[&](const town::Plot& p) {
            return .5*(p.size.x*std::abs(glm::dot(axis,p.right()))+p.size.y*std::abs(glm::dot(axis,p.front)));
        };
        if (std::abs(glm::dot(axis,b.centre-a.centre))>=radius(a)+radius(b)-.001) return true;
    }
    return false;
}

// Sweep the full tile so subdivisions beside a cell seam also see their
// neighbours. Party walls may touch, but the interiors must be disjoint.
inline int conflicts(const std::vector<town::Plot>& plots) {
    struct Entry {
        const town::Plot* plot;
        glm::dvec2 lo,hi;
    };
    std::vector<Entry> spans;
    for (const auto& p:plots) {
        const auto ext=(glm::abs(p.right())*p.size.x+glm::abs(p.front)*p.size.y)*.5;
        spans.push_back({&p,p.centre-ext,p.centre+ext});
    }
    std::sort(spans.begin(),spans.end(),[](auto& a,auto& b){return a.lo.x<b.lo.x;});
    int overlaps=0;
    for (auto a=spans.begin();a!=spans.end();++a)
        for (auto b=a+1;b!=spans.end() && b->lo.x<a->hi.x;++b) {
            if ((!a->plot->compact && !b->plot->compact) || a->hi.y<=b->lo.y || b->hi.y<=a->lo.y) continue;
            if (!separated(*a->plot,*b->plot)) ++overlaps;
        }
    return overlaps;
}

}

TEST_CASE("districts: compact neighbourhoods occupy roughly half the built city area") {
    auto frame=town::startRegion(42,0,town::province::Key(-37,-28));
    frame.neighbours=0;
    const auto& metro=planOf(frame).metro();
    int total=0,compact=0;
    // Measure area, not the share of addresses after subdivision.
    for (const auto& [id,t]:metro.districts()) {
        if (t.use<town::District::Downtown || t.use>town::District::Industrial) continue;
        const town::DistrictField field(metro,t);
        for (int z=0;z<16;++z) for (int x=0;x<16;++x) {
            const auto offset=glm::dvec2(x+.5,z+.5)/16.;
            const auto p=(glm::dvec2(t.cell)+offset)*town::kLayoutSize;
            if (metro.builtCoverage(p)<.25f) continue;
            ++total;
            compact+=field.sample(p).compact;
        }
    }
    REQUIRE(total>20000);
    MESSAGE("compact area ",compact," / ",total);
    CHECK(compact>.4*total);
    CHECK(compact<.6*total);
}

TEST_CASE("districts: compact neighbourhoods double built footprints and retain street clearance") {
    const auto& plan=planOf(town::province::startingArea(town::planet(42).front()));
    const auto root=town::layoutAt(plan.startCentre());
    int selected=0,ordinary=0,split=0,outside=0,onRoad=0;
    for (glm::ivec2 step:std::array{glm::ivec2(0),glm::ivec2(0,-1),glm::ivec2(0,1),glm::ivec2(1,0)}) {
        const auto key=root+step;
        const auto tile=plan.layout(key);
        REQUIRE(tile);
        const auto* district=plan.metro().tile(key);
        REQUIRE(district);
        const town::DistrictField field(plan.metro(),*district);
        CHECK(district_density::conflicts(tile->plots)==0);
        CHECK(std::none_of(tile->plots.begin(),tile->plots.end(),[&](const auto& plot) {
            return plot.compact && !field.sample(plot.centre).compact;
        }));
        constexpr int n=town::kCellsPerLayoutSide;
        for (int z=0;z<n;++z) for (int x=0;x<n;++x) {
            const grid::CellCoord cell{key.x*n+x,key.y*n+z};
            const auto roads=plan.roadsNear(cell,112.);
            for (const auto& b:gen::planCell(plan,cell)) {
                if (b.plot>=-1) continue; // Exclude sheds and regional buildings.
                const auto& plot=tile->plots.at(std::size_t(-b.plot-2));
                if (field.sample(plot.centre).compact) ++selected;
                else ++ordinary;
                if (!plot.compact) continue;
                ++split;
                const glm::dvec2 front(b.forward),right(front.y,-front.x);
                const auto origin=grid::cellOrigin(cell)+glm::dvec2(b.centre);
                const auto boundary=plot.boundary();
                for (auto p:b.outline.ring(b.footprint.min,b.footprint.max))
                    if (!boundary.contains(origin+right*double(p.x)+front*double(p.y),-.005)) ++outside;
                const auto middle=b.footprint.centre();
                const auto at=origin+right*double(middle.x)+front*double(middle.y);
                const auto half=glm::dvec2(b.footprint.size())*.5;
                for (const auto& road:roads.roads)
                    if (!town::footprintClearOfRoad(at,front,half,*road.road)) ++onRoad;
            }
        }
    }
    // Before subdivision these four seed 42 districts produced 5,338
    // addresses inside the density field and 4,487 outside. Count actual
    // buildings after placement and slope checks, including original rows.
    MESSAGE("compact ",selected," / 5338, ordinary ",ordinary," / 4487, new addresses ",split);
    CHECK(selected>1.8*5338);
    CHECK(selected<2.2*5338);
    CHECK(ordinary==doctest::Approx(4487).epsilon(.05));
    CHECK(split>5000);
    CHECK(outside==0);
    CHECK(onRoad==0);
}
