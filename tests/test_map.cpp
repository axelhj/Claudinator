#include "map_image.hpp"
#include "shared_plan.hpp"

#include <doctest.h>

using namespace town;

TEST_CASE("map image: sea, plots, roads and the highway's viaduct where they are") {
    const town::Plan& plan = plan42();
    constexpr int kSize = 1024;
    const std::vector<std::uint8_t> img = mapImage(plan, kSize);
    REQUIRE(img.size() == std::size_t(kSize) * kSize * 4);
    const auto at = [&](glm::dvec2 p) {
        const glm::ivec2 k(mapPixel(p, kSize));
        const std::uint8_t* v = &img[(std::size_t(k.y) * kSize + std::size_t(k.x)) * 4];
        return glm::ivec3(v[0], v[1], v[2]);
    };
    CHECK(glm::length(mapWorld(mapPixel({123.0, -456.0}, kSize), kSize) - glm::dvec2(123.0, -456.0)) < 1e-6);
    const glm::ivec3 sea = at(plan.island().beachDir() * 4000.0);  // off the beach
    CHECK(sea.z > sea.x + 40);  // blue
    const glm::ivec3 ring = at(plan.roads().roads[0].pts[5]);
    CHECK(ring.x > 230);  // a main road: white
    REQUIRE_FALSE(plan.roads().viaducts.empty());
    const Viaduct& v = plan.roads().viaducts[0];
    const Road& hw = plan.roads().roads[v.road];
    for (std::size_t i = 1; i < hw.pts.size(); ++i) {
        const glm::dvec2 mid = (hw.pts[i - 1] + hw.pts[i]) * 0.5;
        const glm::ivec3 c = at(mid);
        CHECK(c.x > c.z + 120);  // orange
        const double at = arcLength(hw, mid);
        if (at > v.a0 + 40.0 && at < v.a1 - 40.0) CHECK(c.y > 170);  // brighter up on the viaduct
    }
    for (const Plot& p : plan.plots())
        if (p.zone == grid::Zone::Downtown && !p.square && p.size.x > 24.0 && p.size.y > 24.0) {
            const glm::ivec3 c = at(p.centre);
            CHECK(std::abs(c.x - c.z) < 30);  // a light grey block
            CHECK(c.x > 150);
            break;
        }
}
