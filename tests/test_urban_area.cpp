#include "urban_area.hpp"
#include <doctest.h>
TEST_CASE("urban circles overlap, vary by seed and cross cell borders continuously") {
    const auto areas = town::urbanAreas(42, {3000, 4000}, 5300);
    const auto repeat = town::urbanAreas(42, {3000, 4000}, 5300);
    REQUIRE(areas.size() == 17);
    for (std::size_t i = 0; i < areas.size(); ++i) {
        CHECK(areas[i].radius >= .3 * 2048);
        CHECK(areas[i].radius <= 1.5 * 2048);
        CHECK(areas[i].centre == repeat[i].centre);
        CHECK(glm::distance(areas[i].centre, areas[0].centre) < areas[i].radius + areas[0].radius);
    }
    CHECK(areas[1].centre != town::urbanAreas(43, {3000, 4000}, 5300)[1].centre);
    for (int z = -2000; z < 10000; z += 37) {
        const glm::dvec2 p(4096, z);
        CHECK(std::abs(town::urbanCoverage(42, areas, p - glm::dvec2(.001, 0)) -
                       town::urbanCoverage(42, areas, p + glm::dvec2(.001, 0))) < .001f);
    }
    CHECK(town::urbanCoverage(42, areas, {3000, 4000}) == 1);
    CHECK(town::urbanCoverage(42, areas, {30000, 40000}) == 0);
}
