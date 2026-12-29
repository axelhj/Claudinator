#pragma once

#include "road_demo.hpp"
#include "pond_view.hpp"
#include "gen/pond_surface.hpp"
#include "swimming.hpp"

#include <doctest.h>
#include <numbers>
#include <unordered_map>
#include <unordered_set>

namespace pond_drives {

inline bool nearLake(const town::Lake& lake,glm::dvec2 p,double range) {
    if (glm::any(glm::lessThan(p+range,lake.lo)) || glm::any(glm::greaterThan(p-range,lake.hi))) return false;
    for (int j=0;j<20;++j) {
        const double a=j*std::numbers::pi*.1;
        const glm::dvec2 d(std::cos(a),std::sin(a));
        for (int i=0;i<=5;++i) if (lake.depth(p+d*(range*.2*i))>0.) return true;
    }
    return false;
}

inline void checkBank(const town::Plan& plan) {
    const auto& ponds=plan.island().ponds();
    const auto view=views::pondView({},plan);
    const auto aim=glm::dvec2(view.target.x,view.target.z);
    const auto* water=ponds.at(aim);
    REQUIRE(water);
    const auto lo=grid::cellAt(aim.x-water->reach(),aim.y-water->reach());
    const auto hi=grid::cellAt(aim.x+water->reach(),aim.y+water->reach());
    double clearance=1.e6;
    int checked=0;
    for (int lod=0;lod<3;++lod) for (int z=lo.z;z<=hi.z;++z) for (int x=lo.x;x<=hi.x;++x) {
        const auto plants=gen::plantCell(plan,{x,z},lod);
        for (const auto& group:plants.groups) if (gen::hasImpostor(group.model)) {
            for (auto k=group.first;k<group.first+group.count;++k) {
                const auto q=plants.data[k].pos;
                const auto p=grid::cellOrigin({x,z})+glm::dvec2(q.x,q.z);
                clearance=std::min(clearance,water->bank(p));
                ++checked;
            }
        }
    }
    MESSAGE("gallery pond x=",aim.x,", z=",aim.y,", trees checked=",checked,", minimum shore clearance=",clearance);
    CHECK(clearance>=.99);
    CHECK(plan.island().ground(aim)<water->surface);
}

// Same real lane routes for the control (old inland lake alone) and new
// basins. Count each shoreline once per drive even if a route loops.
inline void measure(const town::Plan& plan) {
    const auto& ponds=plan.island().ponds();
    RoadDemo demo(plan,grid::kTownCentre);
    demo.changeSpeed(12);
    Camera camera;
    constexpr double range=125.;
    double km=0.;
    std::size_t old=0,newWater=0,passes=0;
    for (const auto start:{grid::kTownCentre,plan.towns().at(1).centre,plan.island().mainCentre()}) {
        demo.restart(start);
        REQUIRE(demo.ready());
        std::unordered_set<unsigned> seen,nearby;
        std::unordered_map<unsigned,double> previous;
        glm::dvec2 low=start,high=start;
        int encounters=0;
        bool natural=false;
        for (int frame=0;frame<18000 && demo.distance()<90000.;++frame) {
            demo.advance(camera,.1);
            const auto eye=camera.precisePosition();
            const glm::dvec2 p(eye.x,eye.z);
            low=glm::min(low,p); high=glm::max(high,p);
            if (!natural && plan.lake()) natural=nearLake(*plan.lake(),p,range);
            for (const auto index:ponds.near(p)) {
                const auto& lake=ponds.all()[index];
                if (lake.bank(p)>range) continue;
                nearby.insert(index);
                bool clear=true;
                for (int i=1;i<8;++i) {
                    const double f=.125*i;
                    if (plan.island().ground(glm::mix(p,lake.centre,f))>glm::mix(eye.y,double(lake.surface),f)) {
                        clear=false;
                        break;
                    }
                }
                if (clear) {
                    if (seen.insert(index).second || demo.distance()-previous[index]>1000.) ++encounters;
                    previous[index]=demo.distance();
                }
            }
        }
        CHECK(double(seen.size()+int(natural))*20.>=demo.distance()*.001);
        km+=demo.distance()*.001;
        old+=natural ? 1u : 0u;
        newWater+=seen.size();
        passes+=encounters;
        MESSAGE("seed 42 drive from ",start.x,",",start.y," km=",demo.distance()*.001,
                " extents=",high.x-low.x," x ",high.y-low.y," original=",int(natural),
                " nearby=",nearby.size()," ponds=",seen.size()," passes=",encounters);
    }
    MESSAGE("seed 42 km=",km," near distinct shores before=",old," after=",newWater+old,
            " drive-bys=",passes," avg minutes at 60 km/h=",km/double(std::max(std::size_t(1),newWater+old)));
    CHECK(km>=265.);
    CHECK(double(newWater+old)*20.>=km);
}

inline void checkIslands(const town::Plan& plan) {
    const auto& land=plan.island();
    int large=0,islands=0,cottages=0,villas=0;
    double rise=0.;
    for (const auto& lake:land.ponds().all()) {
        large+=lake.half.x>=180.;
        if (lake.islet==0.) continue;
        ++islands;
        const auto home=lake.islandCentre();
        CAPTURE(home.x);
        CAPTURE(home.y);
        CHECK(land.ground(home)>lake.surface+2.);
        CHECK(lake.bank(home)>15.);
        CHECK_FALSE(land.inlandWaterLevel(home));
        CHECK_FALSE(phys::swimSurface(land,home,0));
        CHECK(phys::swimSurface(land,lake.centre,0)==lake.surface);
        for (int j=0;j<12;++j) {
            const double a=j*std::numbers::pi/6.;
            const auto peak=home+glm::dvec2(std::cos(a),std::sin(a))*1200.;
            rise=std::max(rise,land.height(peak)-lake.surface);
        }
        // Exercise both the LOD water cutout and the normal cell placement
        // path, including the entrance and its dry walk to the shore.
        if (islands>10 && (villas>0 || lake.islet<33.)) continue;
        const auto cell=grid::cellAt(home.x,home.y);
        const auto origin=grid::cellOrigin(cell);
        const auto houses=gen::planCell(plan,cell);
        const auto house=std::find_if(houses.begin(),houses.end(),[&](const auto& b) {
            return glm::distance(origin+glm::dvec2(b.centre),home)<.05;
        });
        REQUIRE(house!=houses.end());
        CHECK(house->type==gen::BuildingType::Villa);
        CHECK(house->footing>lake.surface);
        CHECK(house->walk.gate.y>house->walk.start.y+5.f);
        CHECK(lake.bank(home+glm::dvec2(house->walk.at(1)))>1.);
        if (house->cottage) ++cottages;
        else ++villas;
        for (const double size:{grid::kCellSize,2048.}) {
            std::vector<Vertex> water;
            gen::addPondSurface(water,land.ponds(),origin,size);
            REQUIRE_FALSE(water.empty());
            for (const auto& vertex:water)
                CHECK(lake.inland(origin+glm::dvec2(vertex.pos.x,vertex.pos.z))<4.);
        }
    }
    MESSAGE("additional basins ",large,", islands ",islands,", highest nearby ridge above the water ",rise);
    CHECK(large>30);
    CHECK(islands>12);
    CHECK(cottages>0);
    CHECK(villas>0);
    CHECK(rise>130.);
}

} // namespace pond_drives
