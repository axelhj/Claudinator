#pragma once

#include "gen/grass_corridors.hpp"
#include "gen/vegetation.hpp"
#include "gen/car.hpp"
#include "gen/colliders.hpp"
#include "shared_plan.hpp"
#include "region_grade.hpp"

#include <doctest.h>
#include <array>

TEST_CASE("grass verges: block candidates match every nearby pavement at distant cell coordinates") {
    using namespace town;
    using Mask=gen::GrassCorridors;
    constexpr int n=Mask::blocks;
    constexpr glm::dvec2 origin(4591104.,-3131392.);
    std::array<Road,7> roads;
    roads[0].width=6.4;
    roads[0].pts={{-7.,2.8},{107.,2.8},{120.,-2.},{246.,13.}};
    roads[1].width=kHighwayWidth;
    roads[1].pts={{-600.,-390.},{640.,427.}};
    roads[2].width=22.;
    roads[2].pts={{-610.,3.},{-20.,209.}};
    roads[3].sidewalk=2.9;
    roads[3].pts={{12.,304.},{59.,66.},{81.,66.},{81.,66.},{251.,13.}};
    roads[4].width=3.1;
    roads[4].pts={{146.,277.},{146.,-4.}};
    roads[5].sidewalk=.95;
    roads[5].pts={{-6.,44.},{283.,227.}};
    roads[6].width=11.;
    roads[6].pts={{285.,88.},{265.,139.},{257.,144.},{512.,701.}};
    std::vector<const Road*> links;
    for (auto& road:roads) {
        for (auto& q:road.pts) q+=origin;
        links.push_back(&road);
    }
    const auto distance=[&](glm::dvec2 p) {
        double nearest=1.e7;
        for (const auto& road:roads) for (std::size_t k=1;k<road.pts.size();++k) {
            const auto v=segmentDistance(p,road.pts[k-1],road.pts[k])-road.halfCorridor();
            nearest=std::min(nearest,v);
        }
        return nearest;
    };
    std::vector<std::uint8_t> mask(n*n,1);
    const Mask map(origin,links,{},mask);
    int edges=0,open=0,hidden=0;
    for (int j=0;j<n;++j) for (int i=0;i<n;++i) {
        const auto slot=std::size_t(j*n+i);
        const auto p=origin+(glm::dvec2(i,j)+.5)*Mask::step;
        const double d=distance(p);
        CHECK(mask[slot]==(d<-Mask::reach ? 0 : d<Mask::reach+.3 ? 3 : 1));
        if (!mask[slot]) continue;
        edges+=(mask[slot]&2)!=0;
        for (double dx:{-1.998,.57,1.998}) for (double dy:{-1.998,-.41,1.998}) {
            const auto at=p+glm::dvec2(dx,dy);
            const bool clear=distance(at)>.3;
            CHECK(map.clear(slot,at)==clear);
            if (mask[slot]&2) clear ? ++open : ++hidden;
        }
    }
    CHECK(edges>120);
    CHECK(open>500);
    CHECK(hidden>500);
}

TEST_CASE("grass verges: apron service lanes taxiways and cross strips remain clear across rotated airfield cells") {
    using namespace town;
    using Mask=gen::GrassCorridors;
    constexpr int n=Mask::blocks;
    int clear=0,paved=0;
    for (const auto axis:{glm::dvec2(.6,.8),glm::dvec2(.28,-.96),glm::dvec2(-1.,0.)}) {
        std::array<Airfield,3> fields{};
        for (int k=0;k<3;++k) {
            auto& field=fields[k];
            field.centre={-2723191.+k*6250.,4176117.21};
            field.along=axis;
            field.side={axis.y,-axis.x};
            field.length=k ? kStripLength : 4520.;
            field.width=k ? kStripWidth : 60.;
            field.military=k==2;
        }
        const auto& field=fields[0];
        for (const auto q:{field.at(hub::crossU,hub::halfLength),field.at(537.,129.),
                           field.at(1078.,hub::taxiV),field.at(-2258.,20.),
                           fields[1].at(-kApronHalf+25.,fields[1].apronTo()+3.),
                           fields[2].at(585.,-15.),fields[2].at(-1168.,0.)}) {
            const auto origin=grid::cellOrigin(grid::cellAt(q.x,q.y));
            std::vector<std::uint8_t> mask(n*n,1);
            const Mask map(origin,{},fields,mask);
            for (int j=0;j<n;++j) for (int i=0;i<n;++i) {
                const auto p=origin+(glm::dvec2(i,j)+.5)*Mask::step;
                const bool expected=std::any_of(fields.begin(),fields.end(),
                    [&](const auto& f){return f.paved(p,Mask::reach);});
                CHECK(map.paved(p)==expected);
                expected ? ++paved : ++clear;
            }
        }
    }
    CHECK(clear>3000);
    CHECK(paved>3000);
}

TEST_CASE("forest ground: a measured slope preserves the regional field and greenbelt decisions") {
    using namespace town;
    const terrain::Island land(42);
    for (int j=-10;j<=10;++j) for (int i=-10;i<=10;++i) {
        const auto p=land.mainCentre()+glm::dvec2(i*847.53,j*1274.42);
        const auto h=land.groundBeforeRoadCuts(p);
        const glm::dvec2 rise(land.groundBeforeRoadCuts(p+glm::dvec2(6.,0.))-h,
                               land.groundBeforeRoadCuts(p+glm::dvec2(0.,6.))-h);
        const double slope=glm::length(rise)/6.;
        const auto sample=grade::measure(land,p);
        CHECK(sample.height==h);
        CHECK(sample.slope==slope);
        CHECK(slopeAt(land,p)==slope);
        for (const auto input:{Region{-1,23.,false},Region{2,33.,false},Region{3,5.,true}}) {
            const bool green=input.green || slope>kMaxBuildSlope || (input.hood<0 && h>160.);
            const auto used=grade::classify(land,p,input,&sample);
            CHECK(used.green==green);
            CHECK(used.hood==input.hood);
            CHECK(used.edge==input.edge);
            CHECK(grade::classify(land,p,input).green==green);
        }
    }
    const grade::Sample limit{160.,kMaxBuildSlope},high{160.001,.09};
    CHECK_FALSE(grade::classify(land,{},Region{},&limit).green);
    CHECK(grade::classify(land,{},Region{},&high).green);
    CHECK_FALSE(grade::classify(land,{},Region{0,31.,false},&high).green);
}

TEST_CASE("grass verges: skewed stream caps extend past the end of the widest bank") {
    using namespace terrain;
    // At a right-angle bend, the outgoing bank at the join slides the
    // signed channel coordinate back by exactly the transverse offset.
    // A centre-line bounding box alone would reject all these points.
    for (const auto kind:{Watercourse::Stream,Watercourse::River}) {
        for (const auto origin:{glm::dvec2(0.),glm::dvec2(5816320.,-4317184.)}) {
            const auto corner=origin+glm::dvec2(132.,128.);
            const RiverPoint bend{corner,18.,8.};
            const Watershed water({{1,{corner-glm::dvec2(100.,0.),19.,8.},bend,kind},
                                   {2,bend,{corner+glm::dvec2(0.,100.),17.,8.},kind}});
            const auto reach=kind==Watercourse::Stream ? 56. : Watershed::kMaxBankReach;
            const auto cap=reach+8.,side=cap*.875;
            for (double extra:{.0001,1.,6.,12.,16.}) {
                const auto along=cap+extra;
                for (bool outgoing:{false,true}) {
                    const auto p=corner+(outgoing ? glm::dvec2(side,-along) : glm::dvec2(along,-side));
                    const auto hit=water.sample(p);
                    REQUIRE(hit);
                    CHECK(hit->id==(outgoing ? 2 : 1));
                    CHECK(hit->kind==kind);
                    CHECK(hit->surface==18.);
                    CHECK(hit->signedBankDistance==doctest::Approx(std::hypot(side,along-side)-8.));
                }
            }
            CHECK_FALSE(water.sample(corner+glm::dvec2(2.1*cap,-side)));
            CHECK_FALSE(water.sample(corner+glm::dvec2(side,-2.1*cap)));
        }
    }
}

TEST_CASE("grass verges: collision streaming preserves every near solid and vehicle in order" *
          doctest::test_suite("full")) {
    using namespace gen;
    const auto& plan=planOf(town::planet(42).front());
    std::size_t skipped=0,trees=0,posts=0,cars=0;
    int cells=0;
    for (const auto& city:plan.metro().metros()) {
        for (auto p:{city.centre,city.centre+glm::dvec2(city.radius+1550.,-371.)}) {
            const auto c=grid::cellAt(p.x,p.y);
            const auto all=plantCell(plan,c,0),physical=collisionPlants(plan,c);
            auto it=physical.groups.begin();
            skipped+=all.data.size()-physical.data.size();
            for (const auto& g:all.groups) {
                float radius=0,height=0;
                if (isGrass(g.model)) {
                    CHECK_FALSE(plantPost(g.model,radius,height));
                    continue;
                }
                // A few hand-planted flowers may be part of a garden.
                while (it!=physical.groups.end() && groundDetail(it->model)) ++it;
                REQUIRE(it!=physical.groups.end());
                CHECK(it->model==g.model);
                REQUIRE(it->count==g.count);
                CHECK(it->lo==g.lo);
                CHECK(it->hi==g.hi);
                CHECK(it->maxScale==g.maxScale);
                trees+=hasImpostor(g.model)*g.count;
                posts+=plantPost(g.model,radius,height)*g.count;
                cars+=isCar(g.model)*g.count;
                for (std::size_t i=0;i<g.count;++i) {
                    const auto& a=all.data[g.first+i];
                    const auto& b=physical.data[it->first+i];
                    CHECK(a.pos==b.pos);
                    CHECK(a.yaw==b.yaw);
                    CHECK(a.tint==b.tint);
                    CHECK(a.scale==b.scale);
                }
                ++it;
            }
            while (it!=physical.groups.end() && groundDetail(it->model)) ++it;
            CHECK(it==physical.groups.end());
        }
        if (++cells>=4) break;
    }
    MESSAGE("omitted ",skipped," fine plants, kept ",trees," trees, ",posts," posts and ",cars," cars");
    CHECK(skipped>50000);
    CHECK(trees>25);
    CHECK(posts>trees);
    CHECK(cars>5);
}
