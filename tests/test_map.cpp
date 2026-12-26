#include "map_image.hpp"
#include "map_lod.hpp"
#include "map_places.hpp"
#include "shared_plan.hpp"

#include <doctest.h>

#include <algorithm>

using namespace town;

TEST_CASE("map image: sea, plots and roads where they are") {
    const town::Plan& plan = plan42();
    constexpr int kSize = 512;
    const std::vector<std::uint8_t> img = mapImage(plan, kSize);
    REQUIRE(img.size() == std::size_t(kSize) * kSize * 4);
    const auto at = [&](glm::dvec2 p) {
        const glm::ivec2 k(mapPixel(p, kSize));
        const std::uint8_t* v = &img[(std::size_t(k.y) * kSize + std::size_t(k.x)) * 4];
        return glm::ivec3(v[0], v[1], v[2]);
    };
    CHECK(glm::length(mapWorld(mapPixel({123.0, -456.0}, kSize), kSize) - glm::dvec2(123.0, -456.0)) < 1e-6);
    const glm::ivec3 sea = at(plan.island().beachDir() * 4000.0);                  
    CHECK(sea.z > sea.x + 40);         
    const glm::ivec3 ring = at(plan.roads().roads[0].pts[5]);
    CHECK(ring.x > 230);                       
    constexpr int kInset = 64;
    const auto ringPoint = plan.roads().roads[0].pts[5];
    const auto inset = mapImage(plan, kInset, 512.0, ringPoint);
    CHECK(inset[(std::size_t(kInset / 2) * kInset + kInset / 2) * 4] > 230);
    for (const Plot& p : plan.plots())
        if (p.zone == grid::Zone::Downtown && !p.square && p.size.x > 24.0 && p.size.y > 24.0) {
            const glm::ivec3 c = at(p.centre);
            CHECK(std::abs(c.x - c.z) < 30);                       
            CHECK(c.x > 150);
            break;
        }
}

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
    for (const Road& r : plan.roads().roads) total += r.kind == RoadKind::Highway ? r.pts.size() - 1 : 0;
    CHECK(lines.size() == total);
}

TEST_CASE("map image: the world level shows the other towns") {
    const town::Plan& plan = plan42();
    constexpr int kSize = 1024;
    const std::vector<std::uint8_t> img = mapImage(plan, kSize, kWorldMapHalf);
    REQUIRE(img.size() == std::size_t(kSize) * kSize * 4);
    const auto at = [&](glm::dvec2 p) {
        const glm::ivec2 k(mapPixel(p, kSize, kWorldMapHalf));
        const std::uint8_t* v = &img[(std::size_t(k.y) * kSize + std::size_t(k.x)) * 4];
        return glm::ivec3(v[0], v[1], v[2]);
    };
    CHECK(glm::length(mapWorld(mapPixel({12345.0, -45678.0}, kSize, kWorldMapHalf), kSize, kWorldMapHalf) - glm::dvec2(12345.0, -45678.0)) < 1e-6);
    REQUIRE(plan.towns().size() > 1);
    int far = 0, light = 0;
    for (const Plot& p : plan.plots()) {
        const double extent = std::max(std::abs(p.centre.x), std::abs(p.centre.y));
        if (extent < kMapHalf || extent >= kWorldMapHalf) continue;
        const glm::ivec3 c = at(p.centre);
        ++far, light += c.x > 120 && std::abs(c.x - c.z) < 40;                       
    }
    MESSAGE(far << " plots past the town's map");
    CHECK(far > 50);
    CHECK(light > far / 2);
}

TEST_CASE("map tiles cover close, regional and distant views with aligned fallbacks") {
    constexpr glm::dvec2 viewPixels(1430.0, 800.0);
    constexpr glm::dvec2 centre(-95000.0, 87000.0);
    constexpr std::array scales{3.0, 17.0, 100.0, 400.0, 1700.0, 11500.0, 85000.0};
    CHECK(mapTileRange(glm::dvec2(-5e7),glm::dvec2(5e7),0).count() > 60000000000LL);
    for (int level = 0; level <= kMapTileLevels; ++level) {
        const double scale = scales[level];
        const auto half = viewPixels * (scale * 0.5);
        CHECK(mapTileLevel(scale, centre - half, centre + half) == level);
    }
    for (int level = 0; level + 1 < kMapTileLevels; ++level) {
        const auto child = mapTileAt(centre, level);
        const auto lo = mapTileCorner(child), hi = lo + mapTileSpan(level);
        const auto parent = mapTileAt((lo + hi) * 0.5, level + 1);
        const auto parentLo = mapTileCorner(parent), parentHi = parentLo + mapTileSpan(level + 1);
        CHECK(glm::all(glm::greaterThanEqual(lo, parentLo)));
        CHECK(glm::all(glm::lessThanEqual(hi, parentHi)));
    }
}

TEST_CASE("map places: separate, complete cycles independent of player distance") {
    const auto& plan = plan42();
    MapPlaces places(plan);
    REQUIRE(places.bases.size() == kMilitaryBases);
    REQUIRE(!places.airports.empty());
    CHECK(places.airports.size() + places.bases.size() == plan.airfields().size());
    bool remote = false;
    for (const auto i : places.airports) {
        CHECK(places.cycleAirfield(false) == i);
        CHECK_FALSE(plan.airfields()[i].military);
        remote |= glm::length(plan.airfields()[i].gate()) > 100000.0;
    }
    CHECK(remote);
    for (const auto i : places.bases) {
        CHECK(places.cycleAirfield(true) == i);
        CHECK(plan.airfields()[i].military);
    }
    CHECK(places.cycleAirfield(true) == places.bases.front());
    CHECK(places.cycleAirfield(false) == places.airports.front());
    REQUIRE(!places.overseas.empty());
    CHECK(places.cycleCity(true)->centre == places.cities[places.overseas.front()].centre);
    CHECK(places.cycleCity(false)->centre == places.cities.front().centre);
    const auto bounds = plan.bounds();
    for (const double sign : {-1.0, 1.0}) {
        const auto edge = mapDestination(sign * bounds.half() * 2.0, bounds);
        CHECK(bounds.contains(grid::cellAt(edge.x, edge.y)));
    }
    const glm::dvec2 distant(421503.125, -150034.789);
    CHECK(mapDestination(distant, bounds) == distant);
}
