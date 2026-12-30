#include "gen/apartment_blocks.hpp"
#include "gen/interior.hpp"
#include "mesh_checks.hpp"
#include "vertex_pack.hpp"
#include "shared_plan.hpp"
#include <doctest.h>
#include <set>

TEST_CASE("apartment districts are selected in two of each three cities, with independent choices by seed") {
    std::set<int> first;
    for (int seed=0;seed<32;++seed) {
        for (int i=0;i<48;i+=3) {
            int chosen=0;
            for (int j=i;j<i+3;++j) {
                const bool on=gen::apartments::selected(seed,j);
                chosen+=on;
                if (!i && !on) first.insert(j);
            }
            CHECK(chosen==2);
        }
    }
    CHECK(first.size()==3);
}

TEST_CASE("apartment wings fit their lot with space at the curb and independent street entrances") {
    using namespace gen::apartments;
    CHECK(layout({10.f,20.f},1,true).count==0);
    CHECK(layout({22.f,11.f},1,true).count==0);
    std::set<int> heights,counts;
    int court=0,staggered=0;
    for (float width:{11.f,22.9f,23.f,33.9f,34.f,43.f,64.f}) for (float depth:{12.f,16.f,24.f,39.f})
        for (int seed=0;seed<96;++seed) {
            const auto group=layout({width,depth},seed,seed%2);
            REQUIRE(group.count>=1);
            REQUIRE(group.count<=3);
            counts.insert(group.count);
            float last=-.5f*width;
            for (int k=0;k<group.count;++k) {
                const auto& w=group.wings[k];
                CHECK(w.width>=9.49f);
                CHECK(w.depth>=8.79f);
                CHECK(w.x-.5f*w.width>last+.69f);
                CHECK(w.front+1.4f<.5f*depth-.48f);
                CHECK(w.front-w.depth>-.5f*depth+.66f);
                last=w.x+.5f*w.width;
                CHECK(last<.5f*width-.69f);
                heights.insert(w.storeys);
            }
            const auto* a=group.wings;
            if (group.count==3 && a[1].front<a[0].front-2.f && a[1].front<a[2].front-2.f) ++court;
            if (group.count==2 && std::abs(a[1].front-a[0].front)>2.f) ++staggered;
        }
    CHECK(court>=30);
    CHECK(staggered>=30);
    CHECK(counts.size()==3);
    CHECK(heights.size()==9);
}

TEST_CASE("apartment wings have residential interiors, stairs, balconies and simpler distant models") {
    using namespace gen;
    std::size_t peak[3]{};
    for (int seed=0;seed<40;++seed) {
        Placement b;
        b.type=BuildingType::Loft;
        b.seed=seed;
        b.apartments=3+seed%9;
        b.lot=seed%2 ? Footprint{{-4.75f,-3.f},{4.75f,5.8f}} : Footprint{{-10.f,-11.f},{10.f,8.f}};
        b.forward={0,1};
        const auto model=b.model();
        const auto& p=model.office;
        b.footprint=footprintOf(model);
        CHECK(p.apartments);
        CHECK_FALSE(p.shops);
        CHECK(p.facade.floors==b.apartments);
        REQUIRE(p.facade.door);
        const auto plan=interiorPlan(b,{0,0});
        REQUIRE(plan);
        CHECK(plan->apartments);
        CHECK(plan->use==InteriorUse::House);
        CHECK(plan->floors.size()==b.apartments);
        REQUIRE(plan->stairs);
        CHECK(plan->door.z==doctest::Approx(p.box.max.y));
        CHECK_FALSE(interiorStairs(*plan,0).empty());
        if (plan->roofParapet>0) CHECK_FALSE(interiorStairs(*plan,b.apartments-1).empty());
        std::size_t last=0;
        for (int lod:{0,1,2}) {
            std::vector<Vertex> v;
            MeshBuilder m(v);
            generateBuilding(m,model,lod);
            mesh_checks::checkValid(v,.75f);
            float projection=0.f;
            for (const auto& vert:v) projection=std::max(projection,vert.pos.z-p.box.max.y);
            CHECK(projection<1.41f);
            if (!lod) {
                CHECK(projection>1.25f);
                const auto mesh=pack::indexedCell(v);
                REQUIRE(mesh.lamps.size()==1);
                const auto door=plan->door;
                CHECK(std::abs(mesh.lamps.front().x-door.x)<.45f);
                CHECK(mesh.lamps.front().z>door.z);
                CHECK(mesh.lamps.front().y>2.65f);
            }
            if (lod) CHECK(v.size()<last);
            peak[lod]=std::max(peak[lod],v.size());
            last=v.size();
        }
    }
    MESSAGE("Peak apartment vertices by distance ",peak[0]," / ",peak[1]," / ",peak[2]);
}

TEST_CASE("apartment landmarks are real occupied lots with walks, never village infill") {
    const auto& plan=plan42();
    int populated=0;
    for (const auto& place:plan.towns()) {
        if (!place.village) continue;
        const auto cell=grid::cellAt(place.centre.x,place.centre.y);
        const auto plots=plan.plotsAt(cell);
        for (const auto& ref:plots.plots) {
            if (!ref.hood->village) continue;
            CHECK_FALSE(gen::apartments::eligible(plan,ref));
            ++populated;
        }
        if (populated>30) break;
    }
    CHECK(populated>0);
    int wings=0,sites=0;
    std::set<std::uint64_t> ids;
    const auto& cities=plan.metro().metros();
    for (std::size_t n=0;n<std::min<std::size_t>(6,cities.size());++n) {
        const auto& city=cities[n];
        const auto centre=grid::cellAt(city.centre.x,city.centre.y);
        for (int dx=-1;dx<=1;++dx) for (int dz=-1;dz<=1;++dz) {
            const grid::CellCoord cell{centre.x+dx,centre.z+dz};
            std::set<int> plots;
            for (const auto& p:gen::planCell(plan,cell)) {
                if (!p.apartments) continue;
                CAPTURE(n); CAPTURE(p.seed);
                CHECK(gen::apartments::selected(plan.seed(),n));
                CHECK(p.walk.gate.y>p.walk.start.y);
                CHECK(p.walk.width>=1.f);
                REQUIRE(ids.insert(p.seed).second);
                const auto plan=gen::interiorPlan(p,grid::cellOrigin(cell));
                REQUIRE(plan);
                CHECK(std::abs(plan->door.x-p.walk.start.x)<.1f);
                CHECK(plan->floors.size()==p.apartments);
                CHECK_FALSE(p.fuel);
                if (plots.insert(p.plot).second) ++sites;
                ++wings;
            }
        }
    }
    MESSAGE("Residential wings ",wings," on ",sites," sites in the first six city centres");
    CHECK(sites>0);
    CHECK(wings>sites);
}
