#pragma once

#include "gen/port_court.hpp"
#include "parking_sites.hpp"
#include "mesh_checks.hpp"

inline void checkPortCourt(const town::Plan& plan,const town::Harbour& h) {
    const auto centre=h.at(0,-120.);
    const auto base=grid::cellAt(centre.x,centre.y);
    int houses=0;
    struct Box { glm::dvec2 at; glm::vec3 half; double y; };
    std::vector<Box> boxes;
    std::array<int,3> walls{},paving{},innerFaces{};
    for (int j=-1;j<=1;++j) for (int i=-1;i<=1;++i) {
        const grid::CellCoord cell{base.x+i,base.z+j};
        const auto origin=grid::cellOrigin(cell);
        for (const auto& p:gen::planCell(plan,cell)) {
            const auto at=origin+glm::dvec2(p.centre);
            if (!p.mediterranean || !h.covers(at)) continue;
            const auto local=h.local(at);
            CHECK((local.x<8. || local.x>76. || local.y< -187. || local.y> -109.));
            const auto view=plan.roadsNear(at-24.,at+24.);
            for (const auto& road:view.roads)
                CHECK(town::footprintClearOfRoad(at,glm::dvec2(p.forward),glm::dvec2(p.lot.size())*.5,*road.road));
            ++houses;
        }
        gen::CellColliders physics;
        physics.cell=cell;
        gen::harbourColliders(physics,plan);
        for (const auto& b:physics.boxes)
            boxes.push_back({h.local(origin+glm::dvec2(b.centre.x,b.centre.z)),b.half,b.centre.y-h.deck});
        for (int lod=0;lod<3;++lod) {
            std::vector<Vertex> mesh;
            gen::addHarbours(mesh,plan,cell,lod);
            std::vector<Vertex> court;
            for (const auto& v:mesh) {
                const auto p=h.local(origin+glm::dvec2(v.pos.x,v.pos.z));
                if (p.y< -105. && p.y> -193. && p.x>=7. && p.x<=77.) {
                    court.push_back(v);
                    if (v.windowId==gen::port::ashlar && v.pos.y>h.deck+7.5 &&
                        std::abs(p.y+167.)<.01 && glm::dot(h.sea,glm::dvec2(v.normal.x,v.normal.z))<-.99)
                        ++innerFaces[lod];
                }
                walls[lod]+=v.windowId==gen::port::ashlar;
                paving[lod]+=v.windowId==0x53510002u;
            }
            if (!court.empty()) mesh_checks::checkValid(court,.995f);
        }
    }
    CHECK(houses>=35);
    for (int lod=0;lod<3;++lod) {
        CHECK(walls[lod]>1000);
        CHECK(paving[lod]==6);
        CHECK(innerFaces[lod]>=3);
    }
    const auto solid=[&](double u,double y,double v) {
        return std::any_of(boxes.begin(),boxes.end(),[&](const Box& b) {
            return std::abs(u-b.at.x)<b.half.x && std::abs(v-b.at.y)<b.half.z && std::abs(y-b.y)<b.half.y;
        });
    };
    CHECK(solid(40.,-1.,8.15));
    for (double x:{-64.,-30.,0.,30.,64.}) CHECK(plan.island().ground(h.at(x,9.))< -2.);
    CHECK(solid(39.,1.,-166.5));
    CHECK(solid(42.,8.,-166.5));
    for (double z=-110.;z>=-175.;z-=.25) {
        REQUIRE(solid(42.,-.075,z));
        REQUIRE_FALSE(solid(42.,1.1,z));
    }
    for (double x=17.;x<=67.;x+=.25) {
        REQUIRE(solid(x,-.075,-148.));
        REQUIRE_FALSE(solid(x,1.1,-148.));
    }
}
