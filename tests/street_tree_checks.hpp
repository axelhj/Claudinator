#pragma once

#include "gen/street_trees.hpp"
#include "gen/vegetation.hpp"
#include "province_survey.hpp"
#include "shared_plan.hpp"

#include <doctest.h>
#include <cmath>

TEST_CASE("urban street trees: even pine-rich cities have scattered conifers instead of conifer rows") {
    const auto& plan=planOf(town::province::startingArea(town::planet(42).front()));
    const auto centre=plan.startCentre();
    REQUIRE(gen::cityStreet(plan,centre));
    Rng r(211);
    int conifers=0,original=0,changedOther=0,changedRural=0;
    for (int row=0;row<200;++row) {
        const auto lead=gen::urbanTree(r,true,false);
        for (int i=0;i<100;++i) {
            const auto p=centre+glm::dvec2((i-50)*9.,(row-100)*9.);
            const auto tree=r.chance(.73f) ? lead : gen::urbanTree(r,true,false);
            const auto planted=gen::streetTree(plan,p,tree,row);
            original+=gen::pine(tree);
            conifers+=gen::pine(planted);
            changedOther+=!gen::pine(tree) && planted!=tree;
            changedRural+=gen::streetTree(plan,p-centre,tree,row)!=tree;
        }
    }
    MESSAGE("urban street conifers ",conifers," / 20000, original ",original);
    CHECK(original>12000);
    CHECK(conifers>50);
    CHECK(conifers<250);
    CHECK(changedOther==0);
    CHECK(changedRural==0);
}

TEST_CASE("urban street trees: sidewalk species match their distant impostors") {
    const auto& plan=planOf(town::province::startingArea(town::planet(42).front()));
    const auto centre=plan.startCentre();
    const auto start=grid::cellAt(centre.x,centre.y);
    int total=0,pines=0,matched=0;
    for (int z=-1;z<=1;++z) for (int x=-1;x<=1;++x) {
        const grid::CellCoord cell{start.x+x,start.z+z};
        const auto roads=plan.roadsNear(cell,50.);
        // Identify the planted rows from their distance to the kerb.
        // Leave park and garden conifers out of the street sample.
        const auto street=[&](glm::vec3 root) {
            const auto p=grid::cellOrigin(cell)+glm::dvec2(root.x,root.z);
            for (const auto& ref:roads.roads) {
                const auto& r=*ref.road;
                if (r.hood<0 || r.sidewalk<.8) continue;
                const auto offset=r.sidewalk>=2.5 ? r.width*.5+1. : r.halfCorridor()+2.4;
                for (std::size_t k=1;k<r.pts.size();++k)
                    if (std::abs(town::segmentDistance(p,r.pts[k-1],r.pts[k])-offset)<.001) return true;
            }
            return false;
        };
        const auto near=gen::collisionPlants(plan,cell),far=gen::plantCell(plan,cell,2);
        for (const auto& g:near.groups) if (gen::hasImpostor(g.model)) {
            for (auto k=g.first;k<g.first+g.count;++k) {
                const auto root=near.data[k].pos;
                if (!street(root)) continue;
                ++total;
                pines+=gen::pine(g.model);
                for (const auto& h:far.groups) if (h.model==g.model)
                    for (auto j=h.first;j<h.first+h.count;++j) matched+=root==far.data[j].pos;
            }
        }
    }
    MESSAGE("sidewalk pines ",pines," / ",total,", same distant model ",matched);
    CHECK(total>100);
    CHECK(pines<.03*total);
    CHECK(matched==total);
}
