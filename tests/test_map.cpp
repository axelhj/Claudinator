#include "map_image.hpp"
#include "map_lod.hpp"
#include "map_places.hpp"
#include "shared_plan.hpp"
#include "gen/cell.hpp"
#include "gen/road_mesh.hpp"
#include "road_surface.hpp"
#include "road_components.hpp"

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


TEST_CASE("country roads: connected roads, remote homes, passes and undeveloped valleys") {
    const auto& plan = plan42();
    const auto& land = plan.island();
    const auto& net = plan.roads();
    RoadComponents network(net);
    int dry = 0, served = 0, gravel = 0, spurs = 0, paved = 0, hills = 0, joins = 0;
    int cabins = 0, houses = 0, lots = 0, turns = 0, shared = 0, accesses = 0;
    REQUIRE(plan.lake());
    for (auto centre : {land.mainCentre() - land.beachDir() * 215000.0,
                        land.mainCentre() + land.beachDir() * 550000.0,
                        (plan.lake()->lo + plan.lake()->hi) * 0.5}) {
        const auto base = layoutAt(centre);
        for (int z = -6; z <= 6; ++z)
            for (int x = -6; x <= 6; ++x) {
                const auto cell = base + glm::ivec2(x, z);
                const auto p = layoutCentre(cell);
                if (land.shore(p) < 40.0 || plan.metro().tile(cell)) continue;
                ++dry;
                const auto roads = plan.countryRoads(p - 1024.0, p + 1023.9);
                served += !roads.roads.empty();
                if (settlementDistrict(plan, cell) == District::Rural && !roads.roads.empty()) {
                    if (const auto layout = plan.layout(cell)) {
                        lots += int(layout->plots.size());
                        if (!layout->plots.empty() && houses < 20) {
                            const auto at = layout->plots.front().centre;
                            const auto buildings = gen::planCell(plan, grid::cellAt(at.x, at.y));
                            for (const auto& building : buildings)
                                if (building.plot < -1 && building.walk.width > 0) ++houses;
                        }
                    }
                }
                for (auto ref : roads.roads) {
                    const auto& r = *ref.road;
                    if (layoutAt(r.pts.front()) != cell) continue;
                    REQUIRE(r.pts.size() >= 2);
                    gravel += r.dirt && !r.deadEnd;
                    paved += !r.dirt;
                    spurs += r.deadEnd;
                    if (r.deadEnd) {
                        const auto end = r.pts.back();
                        if (const auto layout = plan.layout(layoutAt(end)))
                            for (const auto& plot : layout->plots)
                                if (std::abs(glm::distance(plot.centre, end) - 20.0) < 0.01) ++cabins;
                    }
                    double low = 1e9, high = -1e9, bend = 0.0;
                    for (auto q : r.pts) {
                        REQUIRE_FALSE(plan.waterReserved(q, 12.0));
                        REQUIRE(land.ground(q) >= 1.0);
                        low = std::min(low, land.ground(q));
                        high = std::max(high, land.ground(q));
                        bend = std::max(bend, segmentDistance(q, r.pts.front(), r.pts.back()));
                    }
                    turns += bend > 35.0;
                    hills += high - low > 65.0;
                    for (auto q : {r.pts.front(), r.pts.back()}) {
                        const auto links = plan.countryRoads(q - 1.0, q + 1.0);
                        const auto same = [&](const RoadRef& other) { return ref.seedId == other.seedId && r.pts == other.road->pts; };
                        REQUIRE(std::any_of(links.roads.begin(), links.roads.end(), same));
                        shared += links.roads.size() > 1;
                        if (r.deadEnd && q == r.pts.front()) {
                            const bool attached = links.roads.size() > 1 || network.rootAt(q).has_value();
                            REQUIRE(attached);
                        }
                        if (network.rootAt(q)) ++joins;
                        if (network.rootAt(q) && links.roads.size() > 1) ++accesses;
                    }
                }
            }
    }
    MESSAGE(dry, " dry districts, ", served, " served, ", paved, " paved, ", gravel, " gravel, ",
            spurs, " spurs, ", joins, " permanent connections, ", accesses, " interchanges, ",
            lots, " lots, ", cabins, " cabin lots, ", hills, " hill roads");
    CHECK(served > dry * 0.55);
    CHECK(served < dry * 0.96);
    CHECK(paved > 100);
    CHECK(gravel > 80);
    CHECK(spurs > 15);
    CHECK(cabins > 0);
    CHECK(shared > paved + gravel);
    CHECK(joins > 15);
    CHECK(turns > 100);
    CHECK(hills > 5);
    CHECK(lots > 80);
    CHECK(houses > 5);
}

TEST_CASE("country roads: gravel visible in regional tiles and cell meshes has unpaved handling") {
    const auto& plan = plan42();
    const auto& land = plan.island();
    const auto centre = land.mainCentre() - land.beachDir() * 215000.0;
    const auto view = plan.countryRoads(centre - 5500.0, centre + 5500.0);
    const auto found = std::find_if(view.roads.begin(), view.roads.end(), [](const auto& ref) {
        return ref.road->dirt && !ref.road->deadEnd;
    });
    REQUIRE(found != view.roads.end());
    const auto& pts = found->road->pts;
    const auto p = pts[pts.size() / 2];
    CHECK_FALSE(pavedForDriving(plan, {p.x, land.ground(p), p.y}));
    for (const int texel : {2, 12, 72}) {
        const auto map = mapImage(plan, 64, texel * 32.0, p);
        const auto i = (32 * 64 + 32) * 4;
        CHECK(map[i] > map[i + 1]);
        CHECK(map[i + 1] > map[i + 2] + 35);
    }
    for (int lod = 0; lod < 3; ++lod) {
        std::vector<Vertex> vertices;
        gen::addRoads(vertices, plan, grid::cellAt(p.x, p.y), lod);
        CHECK(std::any_of(vertices.begin(), vertices.end(), [](const auto& v) {
            return v.material == std::uint32_t(Material::DirtTrack);
        }));
    }
}

TEST_CASE("country roads: dry land coverage across the map" * doctest::test_suite("full")) {
    const auto& plan = plan42();
    const auto half = plan.bounds().half();
    int dry = 0, served = 0, country = 0, remote = 0;
    for (int i = 1; i <= 8000 && dry < 256; ++i) {
        const auto sample = (glm::fract(glm::dvec2(0.7548776662, 0.5698402910) * double(i)) * 2.0 - 1.0) * half;
        const auto cell = layoutAt(sample);
        const auto p = layoutCentre(cell);
        if (plan.island().shore(p) < 40.0 || plan.waterReserved(p, 20.0)) continue;
        ++dry;
        const auto lo = p - 1024.0, hi = p + 1023.9;
        country += !plan.countryRoads(lo, hi).roads.empty();
        if (!plan.roadsNear(lo, hi).roads.empty()) ++served;
        else if (plan.roadsNear(lo - 1024.0, hi + 1024.0).roads.empty()) ++remote;
    }
    MESSAGE(dry, " scattered dry districts, ", served, " with roads, ", country,
            " with country roads, ", remote, " with no roads within the wider 4 km square");
    REQUIRE(dry == 256);
    CHECK(served > dry / 2);
    CHECK(remote > 5);
}
