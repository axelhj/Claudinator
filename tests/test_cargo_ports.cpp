#include "shared_plan.hpp"
#include "road_components.hpp"
#include "gen/harbour.hpp"

#include <doctest.h>

TEST_CASE("cargo ports reclaim non-beach coast and join the existing road network") {
    const auto& plan=plan42();
    const auto& land=plan.island();
    int count=0;
    for (const auto& h : plan.harbours()) {
        if (!h.cargo()) continue;
        ++count;
        MESSAGE("cargo port ",h.shore.x,", ",h.shore.y," along ",h.sea.x,", ",h.sea.y,
                " original gate elevation ",land.height(h.gate()));
        REQUIRE(h.terminal());
        CHECK(h.roadAccess);
        CHECK(h.halfWidth>=400.);
        CHECK(h.yardDepth>=250.);
        CHECK(land.ground(h.gate())==doctest::Approx(h.deck-.12));
        bool joined=false;
        for (std::size_t i=0;i<plan.roads().roads.size();++i) {
            const auto& road=plan.roads().roads[i];
            if (road.pts.empty() || (road.pts.front()!=h.gate() && road.pts.back()!=h.gate())) continue;
            joined=true;
            CHECK(plan.roadHasAccess(i));
            CHECK(road.width>=town::kCountryWidth);
            CHECK(road.kind==town::RoadKind::Arterial);
        }
        CHECK(joined);
        for (const auto& hood : plan.hoods())
            if (hood.seaside) CHECK(glm::distance(hood.centre,h.shore)>hood.reach+2300.);
        for (int i=-6;i<=6;++i) {
            const double x=i*72.;
            double lo=-h.yardDepth,hi=0.;
            for (int j=0;j<12;++j) {
                const double mid=.5*(lo+hi);
                (land.shore(h.at(x,mid))>0. ? lo : hi)=mid;
            }
            CHECK(land.height(h.at(x,lo-55.))>2.3);
            CHECK(land.ground(h.at(x,68.))< -8.);
            for (double z : {-240.,-120.,0.}) {
                const auto p=h.at(x,z);
                CHECK_FALSE(plan.onAirfield(p,75.));
                CHECK_FALSE(plan.nearRail(p,40.));
                CHECK_FALSE(plan.waterReserved(p,30.));
                CHECK(land.ground(p)==doctest::Approx(h.deck-.12));
            }
        }
    }
    MESSAGE(count," new shipping harbours");
    CHECK(count>=2);
}

TEST_CASE("cargo yards have continuous pavement, freight berths, open truck lanes and solid stacks") {
    const auto& plan=plan42();
    const auto it=std::find_if(plan.harbours().begin(),plan.harbours().end(),[](const auto& h){return h.cargo();});
    REQUIRE(it!=plan.harbours().end());
    const auto& h=*it;
    const auto centre=grid::cellAt(h.shore.x,h.shore.y);
    int stacks=0,ships=0,tanks=0,slabs=0;
    float highest=0.f;
    bool blocked=false;
    for (int j=-3;j<=3;++j) for (int i=-3;i<=3;++i) {
        const grid::CellCoord cell{centre.x+i,centre.z+j};
        gen::CellColliders physics;
        physics.cell=cell;
        gen::harbourColliders(physics,plan);
        for (const auto& box : physics.boxes) {
            const auto at=grid::cellOrigin(cell)+glm::dvec2(box.centre.x,box.centre.z);
            const auto local=h.local(at);
            CHECK(grid::cellAt(at.x,at.y)==cell);
            if (box.half.x==6.05f && box.half.z==1.22f) ++stacks;
            if (box.half.z>60.f && box.half.x>9.f) ++ships;
            if (box.half.x==36.f && box.half.z==32.f) {
                ++slabs;
                CHECK(box.centre.y+box.half.y==doctest::Approx(h.deck));
                continue;
            }
            if (std::abs(local.x)-box.half.x<5. && local.y<0. && box.centre.y-box.half.y<h.deck+4.5)
                blocked=true;
        }
        tanks+=int(physics.posts.size());
        std::vector<Vertex> mesh;
        gen::addHarbours(mesh,plan,cell,2);
        for (const auto& v : mesh) highest=std::max(highest,v.pos.y);
    }
    CHECK(slabs==60);
    CHECK(ships==4);
    CHECK(tanks==16);
    CHECK(stacks>500);
    CHECK(highest>64.f);
    CHECK_FALSE(blocked);
}
