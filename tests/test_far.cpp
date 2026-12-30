                                                                           
#include "rng.hpp"
#include "junction.hpp"
#include "terrain_outer.hpp"
#include "gen/airfield.hpp"
#include "gen/distant_building.hpp"
#include "gen/terrain_mesh.hpp"
#include "world.hpp"
#include "shared_plan.hpp"
#include "stream_fixture.hpp"
#include "distant_forest.hpp"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <thread>

using namespace world;

TEST_CASE("far warehouse roof clears the detailed roof plane across a cell boundary") {
    gen::Placement box;
    box.type = gen::BuildingType::Warehouse;
    box.lot = {{-23.0f, -16.0f}, {23.0f, 16.0f}};
    box.centre = {255.0f, 128.0f};
    for (std::uint64_t seed : {1u, 32u, 61u, 91u}) {
        box.seed = seed;
        const auto model = gen::randomBuilding(box.type, seed, box.lot, 0);
        box.footprint = gen::footprintOf(model);
        REQUIRE(box.centre.x + box.footprint.max.x > float(grid::kCellSize));
        std::vector<Vertex> far, near;
        MeshBuilder distant(far), detailed(near);
        gen::addDistantBuilding(distant, box);
        gen::generateBuilding(detailed, model, 0);
        const auto roof = [](const Vertex& v) {
            return v.material == std::uint32_t(Material::Concrete) && v.normal.y > 0.99f;
        };
        CHECK(std::any_of(near.begin(), near.end(), [&](const Vertex& v) {
            return roof(v) && v.pos.y == doctest::Approx(model.warehouse.height);
        }));
        const std::size_t count = std::count_if(far.begin(), far.end(), roof);
        REQUIRE(count == 6);
        for (const Vertex& v : far)
            if (roof(v)) CHECK(v.pos.y <= model.warehouse.height - 0.19f);
    }
}

TEST_CASE("far tiles: each spot past the cells once, big ones far, none the cells cover") {
    const glm::dvec2 cam{-1200.0, 700.0};
    const std::vector<world::FarTile> tiles = world::farTiles(cam);
    int big = 0;
    for (const world::FarTile& t : tiles) {
        big += t.level == 1;
        const double d = world::tileDistance(t, cam);
        if (t.level == 1) CHECK(d >= world::kFarRange[0]);
        CHECK(d <= world::kFarRange[1]);
    }
    CHECK(big > 20);
    Rng r(5);
    for (int i = 0; i < 3000; ++i) {
        const double a = r.uniform() * 6.2832, d = r.uniform(0.0f, 58000.0f);
        const glm::dvec2 p = cam + glm::dvec2(std::cos(a), std::sin(a)) * d;
        int covering = 0;
        for (const world::FarTile& t : tiles) {
            const glm::dvec2 lo = t.origin(), hi = lo + glm::dvec2(world::kFarTile[std::size_t(t.level)]);
            covering += p.x >= lo.x && p.y >= lo.y && p.x < hi.x && p.y < hi.y;
        }
        CAPTURE(d);
        CHECK(covering <= 1);
        if (d > world::kLodRange.back() + 3000.0) CHECK(covering == 1);                           
        if (d < world::kLodRange.back() - 3000.0) CHECK(covering == 0);                       
    }
}

TEST_CASE("high altitude tiles cover distant points without overlapping nearer tiles") {
    const grid::Bounds bounds{glm::ivec2(6400)};
    const auto tiles = world::farTiles({0.0, 0.0}, bounds, false, 85000.0);
    CHECK(std::any_of(tiles.begin(), tiles.end(), [](const FarTile& t) {
        return t.level == 3 && world::tileDistance(t, {0.0, 0.0}) > 900000.0;
    }));
    for (double distance : {15000.0, 60000.0, 230000.0, 960000.0}) {
        const glm::dvec2 p(distance, distance * 0.02);
        const auto hits = std::count_if(tiles.begin(), tiles.end(), [&](const FarTile& t) {
            const auto o = t.origin();
            const auto hi = o + world::kFarTile[std::size_t(t.level)];
            return glm::all(glm::greaterThanEqual(p, o)) && glm::all(glm::lessThan(p, hi));
        });
        CHECK(hits == 1);
    }
}

TEST_CASE("aerial terrain reaches a landmark 100 kilometres away at ordinary flight altitude") {
    const glm::dvec2 camera{35400.0, -18400.0}, landmark = camera + glm::dvec2(97000.0, 0.0);
    const auto tiles = world::farTiles(camera, {glm::ivec2(6400)}, true, 7100.0);
    const auto hits = std::count_if(tiles.begin(), tiles.end(), [&](const FarTile& t) {
        const auto o = t.origin();
        return glm::all(glm::greaterThanEqual(landmark, o)) &&
               glm::all(glm::lessThan(landmark, o + world::kFarTile[std::size_t(t.level)]));
    });
    CHECK(hits == 1);
}

TEST_CASE("metro parks are unbuilt in the local plan and retained in aerial land cover" * doctest::test_suite("full")) {
    const auto& plan = plan42();
    const auto atlas = plan.parkAtlas();
    REQUIRE(plan.parks().size() >= 4);
    REQUIRE(atlas.bounds.size() == plan.metro().metros().size());
    constexpr int n = town::ParkAtlas::kSide;
    REQUIRE(atlas.coverage.size() == atlas.bounds.size() * n * n * 2);
    for (const auto& park : plan.parks()) {
        const glm::ivec2 borough = town::layoutAt(park.centre);
        CHECK(plan.parkCoverage(park.centre) == 1.0f);
        const auto layout = plan.layout(borough);
        REQUIRE(layout);
        for (const auto& plot : layout->plots) CHECK(park.coverage(plot.centre) <= 0.30f);
        const glm::vec4 bounds = atlas.bounds[park.metro];
        const glm::ivec2 at(glm::floor((park.centre - glm::dvec2(bounds.x, bounds.y)) * (double(bounds.z) * n)));
        REQUIRE(glm::all(glm::greaterThanEqual(at, glm::ivec2(0))));
        REQUIRE(glm::all(glm::lessThan(at, glm::ivec2(n))));
        const auto texel = 2 * ((park.metro * n + std::size_t(at.y)) * n + std::size_t(at.x));
        CHECK(atlas.coverage[texel] > 230);
        CHECK(atlas.coverage[texel + 1] > 0);
    }
}

TEST_CASE("far tiles: the island's ground, tinted by crops and forest; nothing far out at sea" * doctest::test_suite("full")) {
    const town::Plan& plan = plan42();
    const world::FarTile land{0, -3, 2};                               
    const std::vector<Vertex> v = world::farTerrain(plan, land);
    REQUIRE(!v.empty());
    int crops = 0, woods = 0, exact = 0, ground = 0;
    for (const Vertex& x : v) {
        if (x.material != std::uint32_t(Material::Ground)) continue;
        ++ground;
        crops += x.color.x > 1.5f;                                          
        woods += x.color.y < 0.7f;
        const glm::dvec2 p = land.origin() + glm::dvec2(x.pos.x, x.pos.z);
        exact += std::abs(x.pos.y - plan.island().ground(p)) < 0.01;
    }
    MESSAGE(v.size() << " vertices, " << crops << " on crops, " << woods << " in woods, " << exact << " exactly on the ground");
    CHECK(crops > int(v.size()) / 50);
    CHECK(woods > int(v.size()) / 50);
    CHECK(exact > ground / 3);
    for (const int level : {2, 3}) {
        const auto mesh = world::farTerrain(plan, {level, -1, 0});
        REQUIRE_FALSE(mesh.empty());
        int canopy = 0;
        for (const Vertex& x : mesh)
            if (x.material == std::uint32_t(Material::Ground) && x.uv.x > .25f)
                ++canopy;
        CAPTURE(level);
        CHECK(canopy > 10);
    }
    CHECK(world::farTerrain(plan, {1, 6, -6}).empty());                     
}

TEST_CASE("far terrain keeps industrial land and suburbs free of blanket paving" * doctest::test_suite("full")) {
    const town::Plan& plan = plan42();
    for (const auto use : {town::District::Industrial, town::District::Suburb}) {
        const auto& districts = plan.metro().districts();
        const auto tile = std::find_if(districts.begin(), districts.end(),
            [&](const auto& entry) { return entry.second.use == use &&
                glm::length(town::layoutCentre(entry.second.cell)) > 80000.0; });
        REQUIRE(tile != districts.end());
        const auto c = tile->second.cell;
        const auto mesh = world::farTerrain(plan, {0, c.x, c.y});
        int samples = 0, paved = 0;
        for (const Vertex& v : mesh) {
            if (v.material != std::uint32_t(Material::Ground) || v.pos.x <= 0.0f || v.pos.z <= 0.0f ||
                v.pos.x >= world::kFarTile[0] || v.pos.z >= world::kFarTile[0]) continue;
            ++samples;
            paved += v.uv.y > 0.01f;                                            
        }
        CHECK(samples > 100);
        CHECK(paved < samples / 5);
    }
}

TEST_CASE("broad far tiles keep a seeded skyline from planned metro districts" * doctest::test_suite("full")) {
    const town::Plan& plan = plan42();
    REQUIRE_FALSE(plan.metro().metros().empty());
    const glm::dvec2 centre = plan.metro().metros().front().centre;
    const world::FarTile broad{2, int(std::floor(centre.x / world::kFarTile[2])),
                               int(std::floor(centre.y / world::kFarTile[2]))};
    const auto mesh = world::farTerrain(plan, broad);
    int wallVertices = 0;
    double tallest = 0.0;
    std::vector<glm::vec3> skyline;
    for (const Vertex& v : mesh) {
        if (v.material == std::uint32_t(Material::Ground) || v.material == std::uint32_t(Material::Asphalt) ||
            v.material == std::uint32_t(Material::Leaves) || std::abs(v.normal.y) > 0.1f) continue;
        const glm::dvec2 at = broad.origin() + glm::dvec2(v.pos.x, v.pos.z);
        const double rise = double(v.pos.y) - plan.island().ground(at);
        if (rise < 8.0) continue;
        ++wallVertices;
        tallest = std::max(tallest, rise);
        if (skyline.size() < 24) skyline.push_back(v.pos);
    }
    CHECK(wallVertices > 100);                                                                         
    CHECK(tallest > 50.0);                                                     

    const auto repeat = world::farTerrain(plan, broad);
    REQUIRE(repeat.size() == mesh.size());
    std::vector<glm::vec3> repeatSkyline;
    for (const Vertex& v : repeat) {
        if (v.material == std::uint32_t(Material::Ground) || v.material == std::uint32_t(Material::Asphalt) ||
            v.material == std::uint32_t(Material::Leaves) || std::abs(v.normal.y) > 0.1f) continue;
        const glm::dvec2 at = broad.origin() + glm::dvec2(v.pos.x, v.pos.z);
        if (double(v.pos.y) - plan.island().ground(at) < 8.0) continue;
        if (repeatSkyline.size() < skyline.size()) repeatSkyline.push_back(v.pos);
    }
    REQUIRE(repeatSkyline.size() == skyline.size());
    for (std::size_t i = 0; i < skyline.size(); ++i) CHECK(repeatSkyline[i] == skyline[i]);
}

TEST_CASE("near fallback terrain shares the detailed height profile at internal cell edges" * doctest::test_suite("full")) {
    const auto& plan = plan42();
    const world::FarTile tile{0, -3, 2};
    const auto coarse = world::farTerrain(plan, tile);
    REQUIRE_FALSE(coarse.empty());
    const auto corner = tile.origin() + glm::dvec2(grid::kCellSize);
    const auto cell = grid::cellAt(corner.x, corner.y);
    std::map<float, float> boundary;
    for (const Vertex& v : coarse) {
        if (v.material != std::uint32_t(Material::Ground) || v.pos.x != grid::kCellSize ||
            v.pos.z < grid::kCellSize || v.pos.z > 2.0 * grid::kCellSize) continue;
        const auto z = v.pos.z - float(grid::kCellSize);
        const auto [it, fresh] = boundary.try_emplace(z, v.pos.y);
        if (!fresh) it->second = std::max(it->second, v.pos.y);
    }
    REQUIRE(boundary.size() == 33);
    for (int lod = 0; lod < gen::kLodCount; ++lod) {
        std::vector<Vertex> fine;
        gen::addTerrain(fine, plan.island(), cell, lod);
        REQUIRE_FALSE(fine.empty());
        int samples = 0;
        for (const Vertex& v : fine)
            if (v.pos.x == 0.0f && std::abs(v.pos.y - plan.island().ground(corner + glm::dvec2(0, v.pos.z))) < .01f) {
                CHECK(boundary.at(v.pos.z) == v.pos.y);
                ++samples;
            }
        CHECK(samples >= 33);
    }
}

TEST_CASE("far tiles stream in round the camera and leave with it") {
    const auto content = std::make_shared<stream_test::Content>(96);
    World w(content, 4);
    std::map<std::uint64_t, int> far;                                             
    const auto run = [&](glm::dvec2 camera) {
        stream_test::until([&] {
            World::Changes ch = w.update(camera, 1 << 24);
            for (const FarTile& t : ch.farEvictions) REQUIRE(far.erase(t.key()) == 1);
            for (const FarMesh& m : ch.farUploads) far[m.tile.key()] = m.tile.level;
            return w.idle();
        });
        REQUIRE(w.idle());
    };
    const glm::dvec2 a{-4000.0, -4000.0}, b{12000.0, 12000.0};
    run(a);
    CHECK(far.size() == farTiles(a, content->bounds()).size());
    CHECK(w.stats().far == int(far.size()));
    run(b);                                             
    CHECK(far.size() == farTiles(b, content->bounds()).size());
    for (const FarTile& t : farTiles(b, content->bounds())) CHECK(far.contains(t.key()));
}

TEST_CASE("far tiles: a distant town's buildings stand on them (small tiles), on their pads" * doctest::test_suite("full")) {
    const town::Plan& plan = plan42();
    REQUIRE(plan.towns().size() > 1);
    const glm::dvec2 c = plan.towns()[1].centre;
    const world::FarTile t{0, int(std::floor(c.x / world::kFarTile[0])), int(std::floor(c.y / world::kFarTile[0]))};
    const std::vector<Vertex> v = world::farTerrain(plan, t);
    int walls = 0, under = 0;
    for (const Vertex& x : v) {
        if (x.material == std::uint32_t(Material::Ground) || x.material == std::uint32_t(Material::Asphalt) ||
            x.material == std::uint32_t(Material::Leaves)) continue;
        walls += std::abs(x.normal.y) < 0.1f;
        const glm::dvec2 p = t.origin() + glm::dvec2(x.pos.x, x.pos.z);
        under += x.pos.y < plan.island().ground(p) - gen::kMaxPadDrop - 1.0;                           
    }
    MESSAGE(v.size() << " vertices, " << walls << " on walls");
    CHECK(walls > 1000);
    CHECK(std::any_of(v.begin(), v.end(), [](const Vertex& x) {
        return x.material == std::uint32_t(Material::Asphalt);
    }));
    CHECK(under == 0);
    const world::FarTile big{1, int(std::floor(c.x / world::kFarTile[1])), int(std::floor(c.y / world::kFarTile[1]))};
    const auto broad = world::farTerrain(plan, big);
    CHECK(std::any_of(broad.begin(), broad.end(), [](const Vertex& x) {
        return x.material == std::uint32_t(Material::Asphalt) && x.windowId != 0 && x.windowId != gen::kAirfieldPavement;
    }));
}

TEST_CASE("far airfield pavement covers the runway and apron across tile boundaries") {
    const auto& plan = plan42();
    for (bool military : {false, true}) {
        const auto& fields = plan.airfields();
        const auto field = std::find_if(fields.begin(), fields.end(),
            [&](const town::Airfield& a) { return a.military == military; });
        REQUIRE(field != fields.end());
        const auto& strip = *field;
        for (const double size : kFarTile) {
            CAPTURE(military);
            CAPTURE(size);
            for (const auto point : {strip.at(strip.length * .43, 0), strip.at(0, strip.apronFrom() + 40)}) {
                const auto corner = glm::floor(point / size) * size;
                std::vector<Vertex> ground;
                gen::TerrainSurface terrain(ground, kFarQuads, size);
                gen::addTerrainPatch(ground, plan.island(), corner, size, kFarQuads, 60, 0, nullptr, false, &terrain);
                const auto count = ground.size();
                gen::addFarAirfields(ground, plan, corner, size, terrain);
                const auto p = point - corner;
                bool covered = false;
                for (std::size_t i = count; i + 2 < ground.size(); i += 3) {
                    if (ground[i].windowId != gen::kAirfieldPavement) continue;
                    const auto xz = [&](std::size_t k) { return glm::dvec2(ground[k].pos.x, ground[k].pos.z); };
                    const auto cross = [](glm::dvec2 a, glm::dvec2 b) { return a.x * b.y - a.y * b.x; };
                    const auto a = xz(i), b = xz(i + 1), c = xz(i + 2);
                    covered |= cross(b - a, p - a) <= 1e-6 && cross(c - b, p - b) <= 1e-6
                        && cross(a - c, p - c) <= 1e-6 && std::abs(cross(b - a, c - a)) > 1e-5;
                }
                CHECK(covered);
            }
        }
    }
}

TEST_CASE("remote junctions, tiles and connected airport communities use the entire travel envelope") {
    town::JunctionSet points;
    for (double x : {-42949672.96, 0., 42949672.96}) {
        points.emplace(glm::dvec2(x, .125));
        points.emplace(glm::dvec2(x+.01, .125));
    }
    CHECK(points.size()==6);
    const auto& plan=plan42();
    double farthest=0;
    int strips=0, villages=0;
    for (const auto& a : plan.airfields()) {
        if (glm::length(a.centre)<900000.) continue;
        ++strips;
        const auto cell=grid::cellAt(a.centre.x,a.centre.y);
        CHECK(plan.bounds().contains(cell));
        CHECK(plan.island().ground(a.centre)==doctest::Approx(a.height));
        CHECK_FALSE(farTiles(a.centre,plan.bounds()).empty());
        farthest=std::max(farthest,glm::length(a.centre));
    }
    for (const auto& t : plan.towns()) {
        if (!t.village || glm::length(t.centre)<900000.) continue;
        ++villages;
        CHECK(plan.bounds().contains(grid::cellAt(t.centre.x,t.centre.y)));
    }
    MESSAGE("Distant airports " << strips << ", villages " << villages << ", farthest airport in km " << farthest/1000.);
    CHECK(strips >= 8);
    CHECK(villages >= 8);
    CHECK(farthest > 2600000.);
}

TEST_CASE("the inland spine and archipelagos stay dry except at the branching continental straits") {
    const auto& land=plan42().island();
    const auto axis=-land.beachDir();
    const glm::dvec2 side(-axis.y,axis.x);
    const auto shore=[&](glm::dvec2 local) {
        return land.shore(land.mainCentre()+local.x*axis+local.y*side);
    };
    // Require land outside the swept shoreline, water in each channel,
    // and leave only the irregular beach between those bounds unspecified.
    int wet=0,dry=0;
    const auto sample=[&](glm::dvec2 p) {
        const auto d=terrain::outer::divides(land.seed(),p);
        const double gap=std::min(std::abs(d.x)-53500.,d.x>0. ? std::abs(d.y)-37200. : 1.e9);
        if (gap>27500.) { CHECK(shore(p)>0.); ++dry; }
        if (gap< -27500.) { CHECK(shore(p)<0.); ++wet; }
    };
    for (double x=100000.; x<=2300000.; x+=5000.) sample({x,-32000.-37000.*glm::smoothstep(320000.,800000.,x)});
    CHECK(wet>5);
    CHECK(dry>300);
    CHECK(shore({-1740000.,135000.}) > 0.);
    for (double y=-2000000.; y<=2000000.; y+=12000.) CHECK(shore({-81000.,y}) < 0.);
    for (const auto p : {glm::dvec2(142000.,194000.),glm::dvec2(266000.,-192000.),glm::dvec2(440000.,58000.)})
        CHECK(shore(p)>0.);
    for (int i=0; i<2; ++i) {
        int separate=0;
        for (int k=0; k<=10; ++k) {
            const auto p=terrain::outer::chainCentre(land.seed(),i,k);
            sample(p);
            if (k && shore(.5*(p+terrain::outer::chainCentre(land.seed(),i,k-1)))<0.) ++separate;
        }
        CHECK(separate>=6);
    }
    const auto edge=plan42().bounds().mapHalf()-100.;
    for (double t=-edge; t<=edge; t+=25000.)
        for (double e : {-edge,edge}) {
            CHECK(land.shore({e,t})<0.);
            CHECK(land.shore({t,e})<0.);
        }
}
