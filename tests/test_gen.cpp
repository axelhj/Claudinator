#include "gen/shopfront.hpp"
#include "gen/cell.hpp"
#include "desert_village.hpp"
#include "gen/facade.hpp"
#include "gen/windows.hpp"
#include "mesh_checks.hpp"
#include "showcase_land.hpp"
#include <doctest.h>
using namespace gen;
using namespace mesh_checks;

namespace {

const Frame kWall = footprintWalls({0, 0}, {12, 10}, 0.0f)[1].frame;                     
const Rect kCell{{2.0f, 3.5f}, {5.0f, 7.0f}};                                                
const Surface kBrick{Material::Brick};

}              

TEST_CASE("windowId layout: never 0, class in bits 28..30, bit 31 clear") {
    for (std::uint64_t s = 0; s < 200; ++s)
        for (const Glass g : {Glass::Home, Glass::Office, Glass::Shop, Glass::Curtain}) {
            const std::uint32_t id = windowId(s, g);
            CHECK(id != 0);
            CHECK((id >> 28) == std::uint32_t(g));
        }
    CHECK(windowId(1, Glass::Home) != windowId(2, Glass::Home));
}

TEST_CASE("every window kind: opening inside its cell, valid modules at LOD0 and LOD1") {
    for (int k = 0; k < kWindowKinds; ++k) {
        CAPTURE(k);
        Rng r(rng::hash(3, k));
        const WindowSpec s = randomWindow(r, WindowKind(k));
        const Rect o = openingIn(kCell, s);
        CHECK(o.min.x >= kCell.min.x - 1e-5f);
        CHECK(o.max.x <= kCell.max.x + 1e-5f);
        CHECK(o.min.y >= kCell.min.y - 1e-5f);
        CHECK(o.max.y <= kCell.max.y + 1e-5f);
        CHECK(o.w() > 0.3f);
        CHECK(o.h() > 0.3f);

        std::vector<Vertex> lod0, lod1;
        MeshBuilder m0(lod0), m1(lod1);
        const std::uint32_t id = windowId(k, s.glass);
        if (WindowKind(k) == WindowKind::Bay) {
            addBay(m0, kWall, kCell, s, kBrick, kBrick, id, 0);
            addBay(m1, kWall, kCell, s, kBrick, kBrick, id, 1);
        } else if (WindowKind(k) == WindowKind::Dormer) {
            addDormer(m0, kWall, 6.0f, 7.0f, 1.5f, s, kBrick, kBrick, id, 0);
            addDormer(m1, kWall, 6.0f, 7.0f, 1.5f, s, kBrick, kBrick, id, 1);
        } else {
            addWindowModule(m0, kWall, kCell, s, kBrick, id, 0);
            addWindowModule(m1, kWall, kCell, s, kBrick, id, 1);
        }
        checkValid(lod0);
        checkValid(lod1);
        CHECK(lod1.size() * 3 < lod0.size());
                                                                                       
        int glass = 0;
        for (const Vertex& v : lod0) {
            if (v.material != std::uint32_t(Material::Glass)) {
                CHECK(v.windowId == 0);
                continue;
            }
            ++glass;
            CHECK(v.windowId != 0);
            CHECK(v.uv.x >= -1e-4f);
            CHECK(v.uv.x <= 1.0001f);
            CHECK(v.uv.y >= -1e-4f);
            CHECK(v.uv.y <= 1.0001f);
        }
        CHECK((glass > 0) == (WindowKind(k) != WindowKind::RollUp));
    }
}

TEST_CASE("randomWindow is deterministic") {
    Rng a(99), b(99);
    const WindowSpec x = randomWindow(a, WindowKind::Sash), y = randomWindow(b, WindowKind::Sash);
    CHECK(x.width == y.width);
    CHECK(x.cols == y.cols);
    CHECK(x.shutters == y.shutters);
}

TEST_CASE("window showcase builds") {
    std::vector<Vertex> v;
    buildWindowShowcase(v, -30.0f);
    checkValid(v);
}

namespace {

FacadeSpec testFacade() {
    FacadeSpec s;
    s.floors = 4;
    s.corner = 0.5f;
    s.a = defaultWindow(WindowKind::Sash);
    s.b = defaultWindow(WindowKind::Arched);
    s.rhythm = 0b0110;            
    s.rhythmLength = 4;
    s.symmetric = false;
    s.door = true;
    s.seed = 3;
    return s;
}

float frontArea(const std::vector<Vertex>& v, const Frame& f) {
    float a = 0.0f;
    forEachTriangle(v, [&](const Vertex& x, const Vertex& y, const Vertex& z) {
        if (glm::dot(x.normal, f.out) > 0.999f && std::abs(glm::dot(x.pos - f.origin, f.out)) < 1e-3f)
            a += triArea(x, y, z);
    });
    return a;
}

}              

TEST_CASE("facade rhythm: repeats, mirrors, swaps floors, door on the front only") {
    FacadeSpec s = testFacade();
    CHECK(rhythmString(s) == "ABBA");
    CHECK(&windowAt(s, 1, 0, 9, true) == &s.a);
    CHECK(&windowAt(s, 1, 1, 9, true) == &s.b);
    CHECK(&windowAt(s, 1, 4, 9, true) == &s.a);          
    CHECK(&windowAt(s, 0, 4, 9, true) == &s.doorSpec);
    CHECK(&windowAt(s, 0, 4, 9, false) == &s.a);
    s.symmetric = true;
    for (int i = 0; i < 9; ++i) CHECK(&windowAt(s, 2, i, 9, true) == &windowAt(s, 2, 8 - i, 9, true));
    s.swapEvery = 2;
    CHECK(&windowAt(s, 2, 0, 9, true) == &s.b);
    CHECK(&windowAt(s, 3, 0, 9, true) == &s.a);
    s.topOwn = true;
    CHECK(&windowAt(s, 3, 0, 9, true) == &s.top);
}

TEST_CASE("facade at every LOD: valid, fewer vertices, LOD1/2 walls cover the whole wall") {
    const FacadeSpec s = testFacade();
    const Wall wall = footprintWalls({0, 0}, {20, 14}, 0.0f)[2];
    std::size_t last = ~std::size_t(0);
    for (int lod = 0; lod < 3; ++lod) {
        CAPTURE(lod);
        std::vector<Vertex> v;
        MeshBuilder m(v);
        buildFacade(m, wall, s, 0, lod);
        checkValid(v);
        CHECK(v.size() < last);
        last = v.size();
                                                                                         
        const float full = wall.width * facadeHeight(s);
        if (lod == 0) CHECK(frontArea(v, wall.frame) < full * 0.9f);
        else CHECK(frontArea(v, wall.frame) == doctest::Approx(full));
    }
}

TEST_CASE("glass strips carry the strip bit and count panes in uv.x; single windows don't") {
    FacadeSpec s = testFacade();
    s.a = s.b = defaultWindow(WindowKind::Ribbon);
    s.a.glass = s.b.glass = Glass::Office;
    const Wall wall = footprintWalls({0, 0}, {20, 14}, 0.0f)[2];
    for (int lod = 0; lod < 2; ++lod) {
        std::vector<Vertex> v;
        MeshBuilder m(v);
        buildFacade(m, wall, s, 0, lod);
        int strips = 0, singles = 0;
        for (const Vertex& x : v) {
            if (x.windowId == 0) continue;
            const bool strip = (x.windowId & kWindowStrip) != 0;
            strips += strip;
            singles += !strip;
            if (strip) CHECK(((x.windowId >> 28) & 3u) == std::uint32_t(Glass::Office));
            else CHECK(x.uv.x <= 1.0001f);
        }
        CHECK(strips > 0);                   
        CHECK(singles > 0);                          
    }
}

TEST_CASE("painted facade id packs glazing ratios, tint and full floor circuit") {
    const WindowSpec w = defaultWindow(WindowKind::Punched);
    const std::uint32_t id = paintedFacadeId(3.0f, 3.3f, w, 2);
    CHECK((id >> 31) == 1u);
    CHECK(((id >> 22) & 63u) == 63u);
    CHECK((id & 255u) == 2u);
    const float wFrac = float((id >> 17) & 31u) / 31.0f;
    CHECK(wFrac * 3.0f == doctest::Approx(w.width).epsilon(0.05));
}

#include "gen/building.hpp"

TEST_CASE("every building type: valid at every LOD, coarser is smaller, deterministic, in its lot") {
    const Footprint lot{{8, 8}, {32, 32}};
    for (int t = 0; t < kBuildingTypes; ++t) {
        for (std::uint64_t seed = 1; seed <= 6; ++seed) {
            CAPTURE(t);
            CAPTURE(seed);
            std::size_t last = ~std::size_t(0);
            for (int lod = 0; lod < 3; ++lod) {
                CAPTURE(lod);
                std::vector<Vertex> v, again;
                MeshBuilder m(v), m2(again);
                generateBuilding(m, BuildingType(t), seed, lot, int(seed % 4), lod);
                generateBuilding(m2, BuildingType(t), seed, lot, int(seed % 4), lod);
                checkValid(v, 0.5f);
                CHECK(v.size() < last);
                last = v.size();
                REQUIRE(v.size() == again.size());
                CHECK(std::equal(v.begin(), v.end(), again.begin(), [](const Vertex& a, const Vertex& b) {
                    return a.pos == b.pos && a.windowId == b.windowId;
                }));
                int outside = 0;
                for (const Vertex& x : v) {
                    const float slack = x.material == std::uint32_t(Material::Cloth) ? 1.5f : 0.5f;                 
                    outside += x.pos.x < lot.min.x - slack || x.pos.x > lot.max.x + slack ||
                               x.pos.z < lot.min.y - slack || x.pos.z > lot.max.y + slack || x.pos.y < -1e-3f;
                }
                CHECK(outside == 0);
            }
        }
    }
}

TEST_CASE("civic building: steps on the front of every turn, a centred door, inside its lot") {
    const Footprint lot{{0, 0}, {40, 36}};
    const glm::vec2 out[4] = {{0, 1}, {1, 0}, {0, -1}, {-1, 0}};
    int six = 0;
    for (std::uint64_t seed = 1; seed <= 40; ++seed) {
        const int front = int(seed % 4);
        CAPTURE(seed);
        Rng r(seed);
        const CivicParams p = randomCivic(r, lot, front, seed);
        six += p.columns == 6;
        const Footprint f = civicFootprint(p);
        CHECK(f.min.x >= lot.min.x - 1e-3f);
        CHECK(f.min.y >= lot.min.y - 1e-3f);
        CHECK(f.max.x <= lot.max.x + 1e-3f);
        CHECK(f.max.y <= lot.max.y + 1e-3f);
        const bool alongX = front == 0 || front == 2;
        const float w = alongX ? p.box.size().x : p.box.size().y;
        CHECK(repeatAlong(w - 2.0f * p.facade.corner, p.facade.bay).count % 2 == 1);
                                                                                         
        const std::vector<LocalBox> b = civicBoxes(p);
        REQUIRE(b.size() > 4);
        float lastTop = b[1].max.y, lastOut = -1e9f;
        for (std::size_t i = 2; i < b.size() && b[i].min.y <= 0.0f && b[i].max.y < p.plinth - 1e-3f; ++i) {
            const glm::vec2 c = (glm::vec2(b[i].min.x, b[i].min.z) + glm::vec2(b[i].max.x, b[i].max.z)) * 0.5f;
            const float along = glm::dot(c - p.box.centre(), out[front]);
            CHECK(lastTop - b[i].max.y <= 0.19f);
            CHECK(along > lastOut);
            lastTop = b[i].max.y, lastOut = along;
        }
        CHECK(lastTop < 0.2f);                                    
    }
    CHECK(six > 5);
}

TEST_CASE("villa: low and modest, a garage beside the house now and then, in its lot") {
    const Footprint lot{{0, 0}, {24, 36}};
    int garages = 0, oneFloor = 0;
    for (std::uint64_t seed = 1; seed <= 60; ++seed) {
        CAPTURE(seed);
        const int front = int(seed % 4);
        const BuildingParams p = randomBuilding(BuildingType::Villa, seed, front % 2 ? Footprint{{0, 0}, {36, 24}} : lot, front);
        const VillaParams& v = p.villa;
        oneFloor += v.facade.floors == 1;
        std::vector<Vertex> mesh;
        MeshBuilder m(mesh);
        generateVilla(m, v, 0);
        float top = 0.0f;
        for (const Vertex& x : mesh) top = std::max(top, x.pos.y);
        CHECK(top < 11.0f);        
        const Footprint f = villaFootprint(v);
        CHECK(std::max(f.size().x, f.size().y) < 21.0f);                  
        const std::vector<LocalBox> g = villaBoxes(v);
        if (g.empty()) continue;
        ++garages;
                                                                                 
        const glm::vec2 gmin(g[0].min.x, g[0].min.z), gmax(g[0].max.x, g[0].max.z);
        const glm::vec2 gap = glm::max(v.box.min - gmax, gmin - v.box.max);
        CHECK(std::max(gap.x, gap.y) == doctest::Approx(0.0f).epsilon(0.01));
        CHECK(g[0].max.y < top);
        if (v.facade.floors == 1) CHECK(g[0].max.y < v.facade.groundHeight - .1f);
    }
    CHECK(garages > 25);
    CHECK(oneFloor > 20);
}

TEST_CASE("office styles all occur") {
    int count[3] = {};
    for (std::uint64_t seed = 1; seed <= 300; ++seed) {
        Rng r(seed);
        ++count[int(randomOffice(r, {{0, 0}, {24, 24}}, 0, seed).style)];
    }
    CAPTURE(count[0]);
    CAPTURE(count[1]);
    CAPTURE(count[2]);
    for (int c : count) CHECK(c > 45);
}
TEST_CASE("shop fronts: a sign per shop (kind 4, its width and name in the id) and awnings; carports open") {
    int shops = 0, shaded = 0, carports = 0;
    for (std::uint64_t seed = 1; seed <= 40; ++seed) {
        const BuildingParams p = randomBuilding(BuildingType::Loft, seed, {{0, 0}, {24, 18}}, 0);
        if (!p.office.shops) continue;
        ++shops;
        std::vector<Vertex> v;
        MeshBuilder m(v);
        generateBuilding(m, p, 0);
        int signs = 0, canvas = 0;
        for (const Vertex& x : v) {
            if (x.material == std::uint32_t(Material::Cloth)) ++canvas;
            if (x.material != std::uint32_t(Material::Sign)) continue;
            ++signs;
            CHECK((x.windowId & 15u) == 4u);
            CHECK(((x.windowId >> 12) & 15u) < std::uint32_t(kShopNames));
            const float w = float((x.windowId >> 4) & 255u) * 0.1f;
            CHECK(x.uv.x <= w + 0.06f);                                
        }
        CHECK(signs >= 6);
        shaded += canvas > 0;
    }
    CHECK(shops > 20);
    CHECK(shaded > 0);
    CHECK(shaded < shops);
    for (std::uint64_t seed = 0; seed < 60; ++seed) {
        const BuildingParams p = randomBuilding(BuildingType::Shed, seed, {{-10, -10}, {10, 10}}, 0);
        if (!p.shed.carport) continue;
        ++carports;
        const std::vector<LocalBox> b = carportBoxes(p.shed);
        REQUIRE(b.size() == 5);
        CHECK(b.back().min.y == doctest::Approx(p.shed.eave));                                           
        std::vector<Vertex> mesh;
        MeshBuilder m(mesh);
        generateShed(m, p.shed, 2);
        CHECK(std::any_of(mesh.begin(), mesh.end(), [&](const Vertex& v) {
            return v.material == std::uint32_t(Material::StandingSeam) &&
                   v.pos.y > b.back().max.y && v.normal.y > 0.6f && v.normal.y < 0.999f;
        }));
    }
    CHECK(carports > 3);
}
TEST_CASE("showcase plans realize their road and building mixes") {
    const town::RegionFrame frame{.id = 1, .worldSeed = 42, .terrainSeed = 42, .bounds = {glm::ivec2(10)}};
    const auto countBuildings = [&](const town::Plan& plan) {
        std::array<int, kBuildingTypes> counts{};
        for (int z = -4; z <= 4; ++z)
            for (int x = -4; x <= 4; ++x)
                for (const auto& building : planCell(plan, {x, z}))
                    ++counts[std::size_t(building.type)];
        return counts;
    };
    const town::Plan highways(frame, town::Showcase::Highways);
    CHECK(highways.roads().roads.size() >= 3000);
    for (const auto& road : highways.roads().roads) {
        CHECK(road.kind == town::RoadKind::Highway);
        REQUIRE(road.pts.size() > 2);
        CHECK(town::segmentDistance(road.pts[road.pts.size() / 2], road.pts.front(), road.pts.back()) > 2.5);
    }
    CHECK(highways.plots().empty());

    const town::Plan farms(frame, town::Showcase::Farms);
    const auto farmCounts = countBuildings(farms);
    CHECK(farmCounts[std::size_t(BuildingType::Barn)] > 0);
    CHECK(farmCounts[std::size_t(BuildingType::Victorian)] > 0);
    CHECK(std::size_t(farmCounts[std::size_t(BuildingType::Barn)] +
                      farmCounts[std::size_t(BuildingType::Victorian)]) == farms.plots().size());

    const town::Plan industry(frame, town::Showcase::Industry);
    const auto industryCounts = countBuildings(industry);
    CHECK(std::size_t(industryCounts[std::size_t(BuildingType::Warehouse)]) == industry.plots().size() / 2);
    CHECK(std::size_t(industryCounts[std::size_t(BuildingType::Loft)]) == industry.plots().size() / 2);

    const town::Plan airports(frame, town::Showcase::Airports);
    CHECK(airports.plots().empty());
    CHECK(4 * town::kAirfieldHalfSites * town::kAirfieldHalfSites == 15007876);
    const auto nearby = airports.showcaseAirfields({-840.0, -840.0}, {839.0, 839.0});
    CHECK(nearby.size() == 16);
    const auto distant = airports.showcaseAirfields({700001.0, 600001.0}, {700002.0, 600002.0});
    REQUIRE(distant.size() == 1);
    for (const auto& a : nearby) {
        CHECK(airports.island().ground(a.at(a.length * 0.5, 0.0)) == doctest::Approx(a.height));
        CHECK(airports.island().ground(a.gate()) == doctest::Approx(a.height));
    }
    CHECK(std::abs(airports.island().ground({5500.0, 300.0}) -
                   airports.island().ground({6200.0, 300.0})) > 5.0);

    const town::Plan dirt(frame, town::Showcase::Dirt);
    const auto dirtCounts = countBuildings(dirt);
    int occupied = 0;
    for (const int count : dirtCounts) {
        CHECK(count > 0);
        occupied += count;
    }
    CHECK(double(occupied) / double(dirt.plots().size()) == doctest::Approx(0.5).epsilon(0.15));
    for (const auto& road : dirt.roads().roads) {
        CHECK(road.dirt);
        REQUIRE(road.pts.size() > 2);
        CHECK(std::any_of(road.pts.begin(), road.pts.end(), [&](glm::dvec2 p) {
            return town::segmentDistance(p, road.pts.front(), road.pts.back()) > 3.0;
        }));
    }
}
