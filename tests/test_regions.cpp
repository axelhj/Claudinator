#include "shared_plan.hpp"
#include "region_checks.hpp"
#include "crowd/sidewalks.hpp"
#include "camera.hpp"
#include "gen/cell.hpp"
#include "rng.hpp"
#include "world.hpp"
#include "terrain_outer.hpp"
#include "player.hpp"
#include <doctest.h>
#include <unordered_set>
TEST_CASE("region catalogue: deterministic local frames and wide separation") {
    const auto regions = town::catalogue(42);
    const auto repeat = town::catalogue(42);
    CHECK(regions.front().home());
    CHECK(regions.front().origin == glm::dvec2(0.0));
    CHECK(regions.front().bounds.half() == glm::dvec2(grid::kWorldHalf * grid::kTravelScale));
    CHECK(regions[1].population == 650000);
    CHECK(regions[1].origin != town::catalogue(7)[1].origin);
    for (unsigned i = 0; i < regions.size(); ++i) {
        const auto& r = regions[i];
        CAPTURE(i);
        CHECK(r.id == i);
        CHECK(r.worldSeed == 42);
        CHECK(r.origin == repeat[i].origin);
        CHECK(r.terrainSeed == repeat[i].terrainSeed);
        CHECK(r.bounds.halfCells == repeat[i].bounds.halfCells);
        CHECK(r.population == repeat[i].population);
        const glm::dvec2 size = r.bounds.half() * 2.0;
        CHECK(size.x >= 1000000.0);
        CHECK(size.y >= 1000000.0);
        CHECK(size.x <= 10000000.0);
        CHECK(size.y <= 10000000.0);
        const glm::dvec2 local(-37516.5, 10617.25);
        CHECK(glm::distance(r.toLocal(r.toWorld(local)), local) < 1e-7);
        double nearest = 1e10;
        for (unsigned j = 0; j < regions.size(); ++j)
            if (i != j) nearest = std::min(nearest, glm::distance(r.origin, regions[j].origin));
        CHECK(nearest > 65000000.0);
        CHECK(nearest < 115000000.0);
    }
}
namespace {
void checkMetroFootprint(const town::Plan& plan) {
    const auto& metro = plan.metro();
    const auto& land = plan.island();
    const bool extended = plan.frame().home();
    const double extent = extended ? 68000.0 : 1.35 * land.mainlandRadius() + 3000.0;
    const auto lo = town::layoutAt(land.mainCentre() - extent), hi = town::layoutAt(land.mainCentre() + extent);
    std::size_t landTiles = 0;
    for (int z = lo.y; z <= hi.y; ++z)
        for (int x = lo.x; x <= hi.x; ++x) {
            const auto p = town::layoutCentre({x, z});
            landTiles += (extended && land.farShore(p) < 0.0 ? land.shore(p) : land.mainShore(p)) > 0.0;
        }
    std::size_t suburbs = 0, tall = 0, urban = 0;
    for (const auto& [key, tile] : metro.districts()) {
        if (tile.metro != 0) continue;
        ++urban;
        suburbs += tile.use == town::District::Suburb || tile.use == town::District::Upscale;
        tall += tile.use == town::District::Downtown || tile.use == town::District::Midtown ||
                tile.use == town::District::InnerResidential || tile.use == town::District::Commercial;
    }
    REQUIRE(landTiles > 0);
    MESSAGE(urban << " metro districts of " << landTiles << " mainland tiles; "
            << tall << " high-density districts, " << suburbs << " suburban districts");
    CHECK(urban * 2 <= landTiles);
    CHECK(urban > 0);
    CHECK(tall > 0);
}
}              
TEST_CASE("active region: local towns on dry land, roads only to close neighbours" * doctest::test_suite("full")) {
    const town::RegionFrame frame = town::catalogue(42)[1];
    const town::Plan& plan = planOf(frame);
    CHECK(plan.seed() == frame.terrainSeed);
    CHECK(plan.bounds().halfCells == frame.bounds.halfCells);
    CHECK(plan.island().shore({0, 0}) > 0.0);
    const auto& towns = plan.towns();
    REQUIRE(towns.size() > 5);
    REQUIRE(towns.front().population == 650000);
    bool city = false, town = false, village = false, linked = false, unlinked = false;
    for (std::size_t i = 1; i < towns.size(); ++i) {
        const auto& place = towns[i];
        city |= place.city;
        village |= place.village;
        town |= !place.city && !place.village;
        const auto cell = grid::cellAt(place.centre.x, place.centre.y);
        CHECK(plan.bounds().contains(cell));
        CHECK(plan.island().shore(place.centre) > 0.0);
        CHECK(place.population > 0);
        CHECK(place.population < towns.front().population);
        if (place.linkedTo >= 0) {
            linked = true;
            REQUIRE(std::size_t(place.linkedTo) < i);
            const auto& neighbour = towns[std::size_t(place.linkedTo)];
            const double distance = glm::distance(neighbour.centre, place.centre);
            CHECK(distance <= town::kRegionalRoadReach);
            CHECK_FALSE(place.route.empty());
            // A nearby ridge can force a land route to a different neighbour.
            CHECK(neighbour.far == place.far);
            CHECK(glm::distance(place.route.front(), neighbour.centre) < 0.01);
            CHECK(glm::distance(place.route.back(), place.centre) < 0.01);
        } else {
            unlinked = true;
            CHECK(place.route.empty());
        }
    }
    CHECK((city && town && village && linked && unlinked));
    const auto& metro = plan.metro();
    REQUIRE(metro.metros().size() >= 1);
    const auto& primary = metro.metros().front();
    CHECK(primary.population == 650000);
    CHECK(primary.radius >= 2400.0); CHECK(primary.radius <= 6500.0);
    CHECK(metro.district(primary.centre) == town::District::Downtown);
    MESSAGE(primary.centres.size() << " connected metro centres across " << metro.districts().size() << " districts");
    REQUIRE(primary.centres.size() >= 1);
    for (const auto& nucleus : primary.centres) {
        CHECK(metro.district(nucleus) == town::District::Downtown);
        CHECK(glm::distance(nucleus, primary.centre) < 22500.0);
        CHECK(std::any_of(metro.roads().begin(), metro.roads().end(), [&](const town::MetroRoad& road) {
            return glm::distance(road.a, nucleus) < 1e-4 || glm::distance(road.b, nucleus) < 1e-4;
        }));
    }
    const auto key = [](glm::ivec2 cell) { return grid::pack(cell.x, cell.y); };
    std::unordered_set<std::uint64_t> seen{key(town::layoutAt(primary.centre))};
    std::vector<glm::ivec2> pending{town::layoutAt(primary.centre)};
    for (std::size_t n = 0; n < pending.size(); ++n)
        for (const glm::ivec2 d : {glm::ivec2{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
            const auto next = pending[n] + d;
            if (metro.tile(next) && seen.insert(key(next)).second) pending.push_back(next);
        }
    CHECK(seen.size() == std::size_t(std::count_if(metro.districts().begin(), metro.districts().end(),
        [](const auto& entry) { return entry.second.metro == 0; })));
    std::array<int, std::size_t(town::District::Count)> uses{};
    for (const auto& entry : metro.districts())
        if (entry.second.metro == 0) ++uses[std::size_t(entry.second.use)];
    checkMetroFootprint(plan);
    for (const auto use : {town::District::Downtown, town::District::InnerResidential, town::District::Suburb})
        CHECK(uses[std::size_t(use)] > 0);
    std::array<int, 3> roads{};
    double highwayGrade = 0.0, arterialGrade = 0.0, shoulderRise = 0.0;
    for (const auto& road : metro.roads())
        if (road.metro == 0) {
            const bool arterial = road.kind == town::MetroRoadKind::Arterial;
            const double length = glm::distance(road.a, road.b);
            const int steps = int(std::ceil(length / town::kMetroRoadSample));
            REQUIRE(steps > 0);
            double previous = plan.island().height(road.a);
            const auto dir = (road.b - road.a) / length;
            const glm::dvec2 side = 12.0 * glm::dvec2(-dir.y, dir.x);
            for (int k = 1; k <= steps; ++k) {
                const auto p = glm::mix(road.a, road.b, double(k) / steps);
                const auto sample = plan.island().sample(p);
                CHECK(sample.shore >= 60.0);
                double& grade = arterial ? arterialGrade : highwayGrade;
                grade = std::max(grade, std::abs(sample.height - previous) / (length / steps));
                shoulderRise = std::max({shoulderRise, std::abs(plan.island().height(p + side) - sample.height),
                                         std::abs(plan.island().height(p - side) - sample.height)});
                previous = sample.height;
            }
            ++roads[std::size_t(road.kind)];
        }
    CHECK(highwayGrade <= town::kMetroHighwayGrade + 0.00001);
    CHECK(arterialGrade <= town::kMetroArterialGrade + 0.00001);
    CHECK(shoulderRise <= 2.80001);
    CHECK(roads[0] > 0);
    CHECK(roads[2] > 0);
    auto core = town::layoutAt(primary.centre);
    for (const auto& [key, tile] : metro.districts())
        if (tile.metro == 0 && metro.tile(tile.cell + glm::ivec2(1, 0))) {
            const auto west = plan.layout(tile.cell), east = plan.layout(tile.cell + glm::ivec2(1, 0));
            if (west && east && west->hoods.size() > 5 && west->plots.size() > 50 && east->plots.size() > 50) {
                core = tile.cell; break;
            }
        }
    const auto a = plan.layout(core);
    const auto b = plan.layout(core + glm::ivec2(1, 0));
    REQUIRE(a);
    REQUIRE(b);
    CHECK(plan.layout(core) == a);
    CHECK(a->hoods.size() > 5);
    REQUIRE(a->plots.size() > 50);
    CHECK(b->plots.size() > 50);
    const double sharedX = (double(core.x) + 1.0) * town::kLayoutSize;
    std::vector<double> westEnds, eastEnds;
    const auto exits = [&](const town::LayoutTile& tile, std::vector<double>& into) {
        for (const auto& road : tile.streets.roads) {
            if (road.kind != town::RoadKind::Collector || road.hood >= 0) continue;
            for (const auto& end : {road.pts.front(), road.pts.back()})
                if (std::abs(end.x - sharedX) < 1e-5) into.push_back(end.y);
        }
        std::sort(into.begin(), into.end());
        into.erase(std::unique(into.begin(), into.end()), into.end());
    };
    exits(*a, westEnds);
    exits(*b, eastEnds);
    CHECK_FALSE(westEnds.empty());
    CHECK(westEnds == eastEnds);
    for (const auto& plot : a->plots) CHECK(town::layoutAt(plot.centre) == core);
    const auto lo = glm::dvec2(core) * town::kLayoutSize;
    const auto query = plan.roadsNear(lo, lo + town::kLayoutSize);
    const auto lanes = traffic::buildLanes(plan, &query);
    const auto walks = crowd::buildSidewalks(plan, &query);
    CHECK(lanes.lanes.size() > 20);
    CHECK(walks.lanes.size() > 20);
    const auto groundCell = grid::cellAt(a->plots.front().centre.x, a->plots.front().centre.y);
    const auto view = plan.plotsAt(groundCell);
    CHECK(view.tile == a);
    CHECK(!gen::planCell(plan, groundCell).empty());
    const grid::CellCoord edge{frame.bounds.halfCells.x - 1, -frame.bounds.halfCells.y};
    CHECK(frame.bounds.contains(edge));
    CHECK_FALSE(grid::inWorld(edge));
    CHECK(grid::key(edge) != grid::key({-edge.x, edge.z}));
    CHECK_FALSE(frame.bounds.contains({edge.x + 1, edge.z}));
    CHECK_FALSE(world::farTiles(grid::cellOrigin(edge), frame.bounds).empty());
}
TEST_CASE("metro: borough connectors carry local streets and building lots to both sides" * doctest::test_suite("full")) {
    for (const int seed : {42, 43}) {
        CAPTURE(seed);
        const town::Plan& plan = planOf(town::catalogue(seed)[town::kMetroRegion]);
        const auto core = town::layoutAt(plan.metro().metros().front().centre);
        int developed = 0;
        for (const glm::ivec2 dir : {glm::ivec2(1, 0), glm::ivec2(0, 1), glm::ivec2(-1, 0), glm::ivec2(0, -1)}) {
            const auto across = core + dir;
            const auto a = plan.layout(core), b = plan.layout(across);
            if (!a || !b) continue;
            const auto neighbours = town::metroSeams(plan, across);
            for (const auto& road : town::metroSeams(plan, core)) {
                const auto seam = road.pts.front();
                const auto mate = std::find_if(neighbours.begin(), neighbours.end(), [&](const town::Road& other) {
                    return other.pts.front() == seam;
                });
                if (mate == neighbours.end()) continue;
                const auto frontage = [&](const town::LayoutTile& layout, const town::Road& link) {
                    return std::any_of(layout.plots.begin(), layout.plots.end(), [&](const town::Plot& p) {
                        return glm::distance(seam, p.centre) < 225.0 &&
                               town::segmentDistance(p.centre, seam, link.pts.back()) < 50.0;
                    });
                };
                developed += frontage(*a, road) && frontage(*b, *mate);
            }
        }
        CHECK(developed >= 1);
    }
}
TEST_CASE("metro: the downtown can be built even when the preferred site is mountainous" * doctest::test_suite("full")) {
    const town::Plan& plan = planOf(town::catalogue(43)[town::kMetroRegion]);
    REQUIRE(plan.metro().metros().size() >= 1);
    const auto& metro = plan.metro().metros().front();
    CHECK(metro.population == 650000);
    CHECK(plan.metro().district(metro.centre) == town::District::Downtown);
    CHECK(town::slopeAt(plan.island(), metro.centre) <= 0.10);
    const auto downtown = plan.layout(town::layoutAt(metro.centre));
    REQUIRE(downtown);
    CHECK(downtown->plots.size() > 40);
    CHECK(metro.centres.size() >= 1);
    checkMetroFootprint(plan);
}
TEST_CASE("metro: compact cities retain usable residential capacity" * doctest::test_suite("full")) {
    const town::Plan& plan = planOf(town::catalogue(42)[1]);
    const auto& layout = plan.metro();
    std::array<std::vector<std::uint64_t>, std::size_t(town::District::Count)> districts;
    for (const auto& [key, tile] : layout.districts())
        if (tile.metro == 0) districts[std::size_t(tile.use)].push_back(key);
    double total = 0.0;
    for (auto district : {town::District::InnerResidential, town::District::Suburb, town::District::Upscale}) {
        auto& keys = districts[std::size_t(district)];
        std::sort(keys.begin(), keys.end(), [&](std::uint64_t a, std::uint64_t b) {
            return rng::hash(plan.seed(), 0x5309, a) < rng::hash(plan.seed(), 0x5309, b);
        });
        double people = 0.0;
        const int n = int(std::min(keys.size(), std::size_t(16)));
        if (n == 0) continue;                                                                
        for (int i = 0; i < n; ++i) {
            const auto& tile = layout.districts().at(keys[std::size_t(i)]);
            constexpr int side = town::kCellsPerLayoutSide;
            for (int z = 0; z < side; ++z)
                for (int x = 0; x < side; ++x)
                    for (const auto& building : gen::planCell(plan, {tile.cell.x * side + x, tile.cell.y * side + z})) {
                        if (building.plot >= -1) continue;                                                    
                        if (building.type == gen::BuildingType::Victorian || building.type == gen::BuildingType::Villa) {
                            people += 2.7;
                        } else if (building.type == gen::BuildingType::Loft) {
                            const auto p = gen::randomBuilding(building.type, building.seed, building.lot, 0).office;
                            const glm::vec2 dims = building.footprint.size();
                            const double floor = dims.x * dims.y * (p.facade.floors - int(p.shops));
                            people += 0.79 * floor / 65.0 * 2.15;
                        } else if (building.type == gen::BuildingType::HighRise) {
                            const auto p = gen::randomBuilding(building.type, building.seed, building.lot, 0).highRise;
                            const glm::vec2 dims = p.box.size() - (p.podium ? 2.0f * p.towerInset : 0.0f);
                            const double floor = std::max(0.0f, dims.x) * std::max(0.0f, dims.y) * p.floors;
                            people += 0.72 * floor / 65.0 * 2.15;
                        }
                    }
        }
        total += people * keys.size() / n;
        MESSAGE("district " << int(district) << ": tiles " << keys.size() << ", residents per sampled tile " << people / n);
    }
    const double population = layout.metros().front().population;
    MESSAGE("metro residential capacity estimate: " << total);
    CHECK(total >= 10000.0);
    CHECK(total <= population * 2.0);
}
TEST_CASE("normal world has a reachable mainland metro and airports across its extension" * doctest::test_suite("full")) {
    for (const std::uint64_t seed : {42u, 43u}) {
        const town::Plan& plan = planOf(town::catalogue(seed).front());
        const auto& land = plan.island();
        const auto& metro = plan.metro().metros();
        checkCityHighways(plan);
        MESSAGE("seed " << seed << ": " << metro.size() << " compact cities");
        REQUIRE(metro.size() >= 3);
        for (const auto& city : metro) CHECK(city.radius <= 6500.0);
        CHECK(metro.front().population == 650000);
        CHECK(glm::distance(metro[0].centre, metro[1].centre) > 30000.0);
        const auto catalogue = town::catalogue(seed);
        struct Site { glm::dvec2 centre; double radius; };
        std::vector<Site> megacities{{metro[0].centre, 0.0}, {metro[1].centre, 0.0}};
        for (const auto& frame : catalogue)
            if (!frame.home() && frame.population >= 3000000)
                megacities.push_back({frame.origin, glm::length(frame.bounds.half())});
        CHECK(megacities.size() <= 7);
        for (std::size_t i = 0; i < megacities.size(); ++i)
            for (std::size_t j = 0; j < i; ++j)
                CHECK(glm::distance(megacities[i].centre, megacities[j].centre) -
                      megacities[i].radius - megacities[j].radius > 30000.0);
        const auto downtown = plan.layout(town::layoutAt(metro.front().centre));
        REQUIRE(downtown);
        CHECK(downtown->plots.size() > 40);
        CHECK(glm::length(metro.front().centre) > 9500.0);
        checkMetroFootprint(plan);
        const auto inland = -land.beachDir();
        for (double d = 0.0; d <= 320000.0; d += 1000.0)
            CHECK(land.shore(land.mainCentre() + inland * d) > 0.0);
        int remoteAirports = 0;
        for (const auto& a : plan.airfields()) {
            if (a.town >= 0) continue;
            ++remoteAirports;
            CHECK_FALSE(a.military);
            CHECK(a.height == doctest::Approx(land.ground(a.centre)));
            CHECK(std::any_of(plan.roads().roads.begin(), plan.roads().roads.end(), [&](const town::Road& r) {
                return !r.pts.empty() && r.pts.back() == a.gate();
            }));
        }
        checkContinentalVillages(plan, remoteAirports);
    }
}
TEST_CASE("expanded travel regions have outer land and centimetre-scale camera and walking motion") {
    const auto frame = town::catalogue(42)[1];
    const terrain::Island land(frame.terrainSeed, frame.coreBounds(), 48000.0);
    const auto outer = terrain::outer::centre(frame.terrainSeed, {2, 1});
    CHECK(glm::length(outer) > 250000.0);
    CHECK(land.shore(outer) > 25000.0);
    CHECK(land.ground(outer) > 10.0);
    CHECK(frame.bounds.contains(grid::cellAt(outer.x, outer.y)));
    CHECK_FALSE(world::farTiles(outer, frame.bounds).empty());
    const glm::dvec2 nearEdge = frame.bounds.half() - 1500.0;
    Camera camera;
    camera.travelHalf = frame.bounds.half();
    camera.place({nearEdge.x, 70.0, nearEdge.y});
    const auto before = camera.precisePosition();
    for (int i = 0; i < 60; ++i) camera.update({.move = {1, 0, 0}}, 1.0f / 60.0f);
    CHECK(camera.precisePosition().x - before.x == doctest::Approx(Camera::kFlySpeed).epsilon(.0001));
    phys::World world;
    gen::CellColliders floor;
    floor.cell = grid::cellAt(nearEdge.x, nearEdge.y);
    const float span = float(grid::kCellSize);
    floor.triangles = {{0, 0, 0}, {0, 0, span}, {span, 0, 0}, {span, 0, 0}, {0, 0, span}, {span, 0, span}};
    const auto ids = world.addStatic(floor);
    const auto start = grid::cellOrigin(floor.cell) + glm::dvec2(80.125, 80.125);
    phys::Player player(world, {start.x, .04, start.y});
    for (int i = 0; i < 120; ++i) {
        player.step({.move = {1, 0}, .walk = true}, phys::World::kStep);
        world.step();
    }
    CHECK(player.position().x - start.x > 3.2);
    CHECK(player.position().x - start.x < 3.7);
    CHECK(player.onGround());
    world.remove(ids);
}
TEST_CASE("settlement policy applies on outer islands as well as the mainland" * doctest::test_suite("full")) {
    for (const unsigned seed : {42u, 73u}) {
        const town::Plan& plan = planOf(town::catalogue(seed)[2]);
        const auto outer = terrain::outer::centre(plan.seed(), {2, 1});
        const auto tile = town::layoutAt(outer);
        int settled = 0, empty = 0;
        for (int z = -12; z <= 12; ++z)
            for (int x = -12; x <= 12; ++x) {
                const auto cell = tile + glm::ivec2(x, z);
                const auto use = town::settlementDistrict(plan, cell);
                CHECK(use == town::settlementDistrict(plan, cell));
                if (use == town::District::Rural) ++empty;
                else if (use == town::District::Farmstead) {
                    const auto farm = plan.farmAt(town::layoutCentre(cell));
                    settled += plan.farmstead(farm);
                } else if (const auto layout = plan.layout(cell); layout && !layout->plots.empty()) ++settled;
            }
        CHECK(settled > 4);
        CHECK(empty > 500);
    }
}
