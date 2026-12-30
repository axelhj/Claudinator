#pragma once

#include "gen/grass_corridors.hpp"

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
