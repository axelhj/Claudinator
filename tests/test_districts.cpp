#include "gen/cell.hpp"
#include "shared_plan.hpp"

#include <doctest.h>
#include <algorithm>
#include <cmath>

namespace {

template<class Check>
void districtBuildings(const town::Plan& plan,glm::ivec2 cell,Check check) {
    constexpr int n=town::kCellsPerLayoutSide;
    for (int z=0;z<n;++z) for (int x=0;x<n;++x) {
        const grid::CellCoord key{cell.x*n+x,cell.y*n+z};
        const auto origin=grid::cellOrigin(key);
        for (const auto& p:gen::planCell(plan,key))
            if (p.plot<-1) check(p,origin);
    }
}

} // namespace

TEST_CASE("districts: compact jungle markets and villages stay low rise at ports and inland" * doctest::test_suite("full")) {
    const auto& plan=planOf(town::planet(42)[town::kJungleRegion]);
    const auto& metro=plan.metro();
    REQUIRE(plan.island().jungle());
    REQUIRE(metro.metros().size()>3);
    CHECK(metro.districts().size()<=4*metro.metros().size());
    for (const auto& route:metro.roads()) CHECK(route.kind==town::MetroRoadKind::Arterial);
    for (const auto& town:plan.towns()) CHECK(town.population<=18000);
    int active=0,homes=0,shops=0;
    for (const auto& city:metro.metros()) {
        CHECK(city.radius<1000.);
        CHECK(city.population<=18000);
        CHECK(city.centres.size()==1);
        const auto cell=town::layoutAt(city.centre);
        const auto tile=plan.layout(cell);
        REQUIRE(tile);
        if (tile->plots.empty()) continue;
        ++active;
        districtBuildings(plan,cell,[&](const gen::Placement& p,glm::dvec2) {
            CHECK(p.type!=gen::BuildingType::HighRise);
            CHECK(p.rowFloors<=3);
            CHECK_FALSE(p.apartments);
            if (p.rowFloors) {
                ++shops;
                CHECK(p.model().office.facade.floors==int(p.rowFloors));
            }
            if (p.type==gen::BuildingType::Villa || p.type==gen::BuildingType::Victorian) ++homes;
        });
    }
    MESSAGE("compact centres ",active,", houses ",homes,", shop houses ",shops);
    CHECK(active>=4);
    CHECK(homes>shops);
    CHECK(shops>30);
}
