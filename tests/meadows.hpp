#pragma once

#include "gen/forest.hpp"
#include "gen/grass.hpp"
#include "gen/meadow.hpp"
#include "gen/tree_habitat.hpp"

#include <doctest.h>

namespace meadow_tests {

inline void openings(const town::Plan& plan) {
    const auto& land = plan.island();
    int samples = 0, closed = 0, gaps = 0;
    for (int j = -40; j <= 40; ++j) for (int i = -40; i <= 40; ++i) {
        const auto p = land.mainCentre() + glm::dvec2(i,j) * 157.;
        if (land.ponds().at(p,120.) || land.nearRiver(p,120.)) continue;
        const auto field = gen::meadowAt(land,p);
        ++samples;
        closed += field.opening == 0.f;
        gaps += field.opening > .95f;
    }
    REQUIRE(samples > 500);
    CHECK(closed > samples * .6);
    CHECK(gaps > samples * .035);
    CHECK(gaps < samples * .22);

    int lakes = 0, grassy = 0, sparse = 0;
    for (const auto& lake : land.ponds().all()) {
        if (lake.urban || lake.half.x < 180. || lake.surface > 440.f || lake.surface < 10.f) continue;
        if (lake.islet > 0.) CHECK(gen::meadowAt(land,lake.islandCentre()).shore == 0.f);
        int open = 0;
        for (int j = 0; j < 12; ++j) {
            const double a = .5235987755982988 * j;
            const auto rim = lake.edge({std::cos(a),std::sin(a)});
            const auto p = rim + glm::normalize(rim - lake.centre) * 18.;
            const auto site = gen::canopyAt(plan,p);
            if (site.opening > .9f) {
                ++open;
                sparse += site.density > .01f && site.density < .13f;
            }
        }
        grassy += open >= 7;
        if (++lakes == 48) break;
    }
    MESSAGE(gaps, " deep glades in ", samples, " samples, ", grassy, " of ", lakes, " lakes mostly open");
    REQUIRE(lakes >= 12);
    CHECK(grassy > lakes * .65);
    CHECK(sparse > lakes * 5);
}

struct Counts {
    int trees = 0, leafy = 0, scrub = 0, small = 0, grass = 0, tall = 0;

    template<class InBand>
    void inspect(const town::Plan& plan, glm::dvec2 anchor, InBand inBand) {
        const auto cell = grid::cellAt(anchor.x,anchor.y);
        const auto origin = grid::cellOrigin(cell);
        std::vector<gen::Plant> plants;
        gen::addForest(plants,plan,cell,1);
        gen::addGrass(plants,plan,cell,{},{});
        for (const auto& t : plants) {
            const auto p = origin + glm::dvec2(t.pos.x,t.pos.z);
            if (!inBand(p)) continue;
            if (gen::hasImpostor(t.model)) {
                ++trees;
                leafy += !gen::isPineModel(t.model) && !gen::isPalmModel(t.model);
            } else if (gen::shrub(t.model)) {
                ++scrub;
                small += t.scale < 1.55f;
            } else if (gen::plantedGrass(t.model)) {
                ++grass;
                tall += t.scale > 1.55f;
            }
        }
    }

    void check() const {
        MESSAGE(leafy, " hardwoods in ", trees, " trees, ", small, "/", scrub, " low shrubs, ",
                tall, "/", grass, " tall tufts");
        CHECK(trees > 2);
        CHECK(scrub > 4);
        CHECK(small > scrub * .7);
        CHECK(grass > 150);
        CHECK(tall > grass * .76);
    }
};

inline void banks(const town::Plan& plan) {
    const auto& land = plan.island();
    Counts lakeBank, streamBank;
    int lakes = 0, streams = 0;
    for (const auto& lake : land.ponds().all()) {
        if (lake.urban || lake.half.x < 180. || lake.surface > 390.f || lake.surface < 10.f) continue;
        const auto p = lake.edge({1.,0.}) + lake.axis * 18.;
        if (gen::canopyAt(plan,p).opening < .97f) continue;
        lakeBank.inspect(plan,p,[&](glm::dvec2 q) {
            const double d = lake.bank(q);
            return d > 5. && d < 36. && gen::meadowAt(land,q).shore > .95f;
        });
        if (++lakes == 3) break;
    }
    glm::dvec2 previous(1.e8);
    for (const auto& reach : land.watershed().reaches()) {
        if (reach.kind != terrain::Watercourse::Stream || reach.from.surface > 390. || reach.from.surface < 10.) continue;
        const auto p = reach.from.position;
        const auto local = p - grid::cellOrigin(grid::cellAt(p.x,p.y));
        const auto margin = glm::min(local,grid::kCellSize-local);
        if (glm::distance(p,previous) < 2800. || std::min(margin.x,margin.y) < 64.) continue;
        previous = p;
        streamBank.inspect(plan,p,[&](glm::dvec2 q) {
            const auto river = land.watershed().sample(q);
            return river && gen::streamBank(*river) > .85f && river->signedBankDistance > 1.;
        });
        if (++streams == 3) break;
    }
    REQUIRE(lakes == 3);
    REQUIRE(streams == 3);
    lakeBank.check();
    streamBank.check();
    CHECK(streamBank.leafy > streamBank.trees * .78);
}

} // namespace meadow_tests
