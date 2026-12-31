#include "continental_shelves.hpp"
#include "province_survey.hpp"
#include "terrain_outer.hpp"
#include "world_atlas.hpp"

#include <doctest.h>
#include <array>
#include <cmath>

namespace {

using Point=glm::dvec2;
using Key=town::province::Key;
constexpr double edge=town::kChartSpan*.5;

// Shores used by existing campaigns, before the outer sea was infilled.
double established(const terrain::Island& land,Point p) {
    const auto original=terrain::outer::regionalShore(land.seed(),p,-land.beachDir());
    return terrain::outer::shelfIslands(land.seed(),p,original);
}

TEST_CASE("headlands: settled shores and atlas heights agree on every chart") {
    using namespace town;
    for (auto seed:{42,50,197}) for (auto frame:planet(seed)) {
        CAPTURE(seed);
        CAPTURE(frame.id);
        frame.streaming=true;
        const auto sim=province::terrainBase(frame);
        const auto sheet=atlas::surveyLand(frame);
        int establishedLand=0,moved=0,disagree=0;
        for (int j=-36;j<=36;++j) for (int i=-36;i<=36;++i) {
            const Point p=Point(i+.37,j-.21)*(edge/37.);
            const double coast=sim.shore(p);
            const double old=established(sim,p);
            if (old>0.) {
                ++establishedLand;
                moved+=old!=coast;
            }
            disagree+=coast!=sheet.shore(p) || sim.height(p)!=sheet.height(p);
        }
        CHECK(establishedLand>400);
        CHECK(moved==0);
        CHECK(disagree==0);
    }
}
}
