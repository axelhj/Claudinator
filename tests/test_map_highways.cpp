#include "map_image.hpp"
#include "shared_plan.hpp"

#include <doctest.h>

using namespace town;

TEST_CASE("map: the highways as lines, on their viaducts where they are") {
    const town::Plan& plan = plan42();
    const std::vector<MapLine> lines = mapHighways(plan);
    REQUIRE_FALSE(plan.roads().viaducts.empty());
    const Viaduct& v = plan.roads().viaducts[0];
    const Road& hw = plan.roads().roads[v.road];
    int on = 0, decks = 0, far = 0;
    for (const MapLine& l : lines) {
        CHECK(l.width > 10.0);
        const double s = arcLength(hw, (l.a + l.b) * 0.5);
        const bool mine = std::find(hw.pts.begin(), hw.pts.end(), l.a) != hw.pts.end();
        if (mine && s > v.a0 + 40.0 && s < v.a1 - 40.0) ++on, decks += l.deck;
        far += std::max(std::abs(l.a.x), std::abs(l.a.y)) > kMapHalf;
    }
    CHECK(on > 2);
    CHECK(decks == on);
    CHECK(far > 20);
    std::size_t total = 0;
    for (const Road& r : plan.roads().roads) total += (r.highwayRoute() || r.kind==RoadKind::Ring) ? r.pts.size() - 1 : 0;
    std::size_t urban = 0;
    for (const auto& road : plan.roads().roads)
        if (road.kind==RoadKind::Ring || (road.crosstown && road.highwayRoute())) urban += road.pts.size()-1;
    for (const auto& road : plan.metro().roads())
        if (road.kind != MetroRoadKind::Arterial) ++total, ++urban;
    CHECK(urban > 0);
    CHECK(std::size_t(std::count_if(lines.begin(), lines.end(), [](const auto& line) { return line.urban; })) == urban);
    CHECK(lines.size() == total);
}
