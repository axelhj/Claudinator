#include "gen/cell.hpp"
#include "shared_plan.hpp"
#include "world.hpp"

#include <doctest.h>

#include <chrono>
#include <cstring>
#include <map>
#include <thread>
#include <utility>

using namespace world;

namespace {

                                                                                        
                               
template <class V>
std::uint64_t meshHash(const std::vector<V>& v, std::uint64_t h = 0xcbf29ce484222325ull) {
    static_assert(sizeof(Vertex) == 13 * 4 && sizeof(PackedVertex) == 8 * 4);
    const auto* p = reinterpret_cast<const unsigned char*>(v.data());
    for (std::size_t i = 0; i < v.size() * sizeof(V); ++i) h = (h ^ p[i]) * 0x100000001b3ull;
    return h;
}
std::uint64_t meshHash(const pack::Mesh& m) { return meshHash(m.indices, meshHash(m.vertices)); }

using Resident = std::map<std::pair<int, int>, std::pair<int, std::uint64_t>>;              

                                                                                               
void settle(World& w, glm::dvec2 camera, Resident& res, std::size_t budget = 1 << 20) {
    for (int i = 0; i < 200000 && (i == 0 || !w.idle()); ++i) {                                   
        World::Changes ch = w.update(camera, budget);
        for (const grid::CellCoord c : ch.evictions) REQUIRE(res.erase({c.x, c.z}) == 1);
        for (const CellMesh& m : ch.uploads) res[{m.cell.x, m.cell.z}] = {m.lod, meshHash(m.mesh)};
        if (ch.uploads.empty()) std::this_thread::yield();
    }
    REQUIRE(w.idle());
}

}              

TEST_CASE("LOD rings with hysteresis") {
    CHECK(chooseLod(0.0, kNone) == 0);
    CHECK(chooseLod(250.0, kNone) == 0);
    CHECK(chooseLod(251.0, kNone) == 1);
    CHECK(chooseLod(1001.0, kNone) == 2);
    CHECK(chooseLod(3000.0, kNone) == 2);
    CHECK(chooseLod(5001.0, kNone) == kNone);
                                                          
    CHECK(chooseLod(250.0 + kHysteresis - 1.0, 0) == 0);
    CHECK(chooseLod(250.0 + kHysteresis + 1.0, 0) == 1);
    CHECK(chooseLod(251.0, 1) == 1);
    CHECK(chooseLod(249.0, 1) == 0);
    CHECK(chooseLod(5000.0 + kHysteresis - 1.0, 2) == 2);
    CHECK(chooseLod(5000.0 + kHysteresis + 1.0, 2) == kNone);
    CHECK(chooseLod(3000.0, 0) == 2);                                              
}

TEST_CASE("projected terrain error refines a steep cell and retains it through a reversal") {
    CHECK(world::chooseLod(285.0, world::kNone, 0.0) == 1);
    CHECK(world::chooseLod(285.0, world::kNone, 0.0, 1.0) == 0);
    CHECK(world::chooseLod(318.0, 0, 0.0, 0.5) == 0);
    CHECK(world::chooseLod(318.0, 1, 0.0, 0.5) == 1);
    CHECK(world::chooseLod(340.0, 0, 0.0, 1.0) == 1);
}

TEST_CASE("high flight shrinks the detailed rings and landing restores them") {
    CHECK(chooseLod(0.0, kNone, 125.0) == 0);
    CHECK(chooseLod(1250.0, kNone, 125.0) == 2);
    CHECK(chooseLod(0.0, kNone, 550.0) == 2);
    CHECK(chooseLod(1250.0, kNone, 550.0) == 2);
    CHECK(chooseLod(2000.0, 2, 550.0) == kNone);
    CHECK(chooseLod(0.0, 2, 2.0) == 0);
    CHECK(chooseLod(2000.0, kNone, 2.0) == 2);
}

TEST_CASE("metro streaming requests near detail directly during warmup and play") {
    for (const bool warming : {false, true}) {
        CAPTURE(warming);
        World w(town::catalogue(42)[1], 4);
        const auto at = w.plan().metro().metros().front().centre;
        const auto here = grid::cellAt(at.x, at.y);
        std::vector<int> lods;
        for (int i = 0; i < 200000 && w.residentLod(here) != 0; ++i) {
            const auto ch = w.update(at, 1 << 22, warming);
            for (const CellMesh& m : ch.uploads)
                if (m.cell == here) lods.push_back(m.lod);
            if (ch.uploads.empty()) std::this_thread::yield();
        }
        const std::vector<int> expected{0};
        CHECK(lods == expected);
    }
}

TEST_CASE("startup prefetch keeps queued meshes and can present while older coverage lingers") {
    struct QuickWorld final : WorldContent {
        const town::Plan& plan() const override { return plan42(); }
        grid::Bounds bounds() const override { return {glm::ivec2(24)}; }
        bool urban(glm::dvec2) const override { return false; }
        CellMesh makeCell(grid::CellCoord c, int lod) const override { return {c, lod, {}, {}}; }
        FarMesh makeFar(const FarTile& t) const override { return {t, {}}; }
    };
    World w(std::make_shared<QuickWorld>(), 2);
    const glm::dvec2 first(-128.0, 128.0), second(2800.0, 128.0);
    for (int i = 0; i < 10; ++i) {
        const auto ch = w.update(first, 0, true);
        CHECK(ch.uploads.empty());
        CHECK(ch.farUploads.empty());
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    CHECK_FALSE(w.startupReady());
    for (const glm::dvec2 at : {first, second}) {
        for (int i = 0; i < 200 && (i == 0 || !w.startupReady()); ++i) {
            w.update(at, 1 << 20, true);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        CHECK(w.startupReady());
        CHECK_FALSE(w.idle());
        CHECK(w.residentLod(grid::cellAt(at.x, at.y)) == 0);
    }
}

TEST_CASE("cell distance is to the nearest point of the cell") {
    CHECK(cellDistance({0, 0}, {100.0, 100.0}) == 0.0);
    CHECK(cellDistance({1, 0}, {0.0, 100.0}) == doctest::Approx(256.0));
    CHECK(cellDistance({-1, -1}, {3.0, 4.0}) == doctest::Approx(5.0));
}

TEST_CASE("cell meshes depend only on seed, cell and lod, never on request order") {
    const grid::CellCoord cells[] = {{0, 0}, {-1, 0}, {3, -2}, {-20, 17}, {31, -32}};
    std::vector<std::uint64_t> forward, backward;
    const town::Plan& p7 = planOf(7);
    for (int lod = 0; lod < gen::kLodCount; ++lod)
        for (const grid::CellCoord c : cells) forward.push_back(meshHash(gen::generateCell(p7, c, lod)));
    for (int lod = gen::kLodCount - 1; lod >= 0; --lod)
        for (int i = 4; i >= 0; --i)
            backward.insert(backward.begin(), meshHash(gen::generateCell(p7, cells[i], lod)));
    CHECK(forward == backward);
    CHECK(meshHash(gen::generateCell(p7, {3, -2}, 0)) != meshHash(gen::generateCell(planOf(42), {3, -2}, 0)));
    CHECK(meshHash(gen::generateCell(p7, {3, -2}, 0)) != meshHash(gen::generateCell(p7, {3, -1}, 0)));
}

TEST_CASE("coarser LODs have fewer vertices") {
    const grid::CellCoord downtown{0, -2};
    const town::Plan& plan = planOf(7);
    const std::size_t n0 = gen::generateCell(plan, downtown, 0).size();
    const std::size_t n1 = gen::generateCell(plan, downtown, 1).size();
    const std::size_t n2 = gen::generateCell(plan, downtown, 2).size();
    CHECK(n0 > n1);
    CHECK(n1 > n2);
    CHECK(n2 > 8 * 8 * 6 + 4 * 8 * 6);                          
}

TEST_CASE("threaded streaming matches direct generation; moving evicts and refines") {
    World w(42, 4, false);
    Resident res;
    const glm::dvec2 start{100.0, -50.0};
    settle(w, start, res, 64 * 1024);                                             

    std::size_t inRange = 0;
    for (int z = grid::kMinCell; z <= grid::kMaxCell; ++z)
        for (int x = grid::kMinCell; x <= grid::kMaxCell; ++x) {
            const grid::CellCoord c{x, z};
            const int want = chooseLod(cellDistance(c, start), kNone);
            const auto it = res.find({x, z});
            if (want == kNone) {
                CHECK(it == res.end());
                continue;
            }
            ++inRange;
            REQUIRE(it != res.end());
            CHECK(it->second.first == want);
            CHECK(w.residentLod(c) == want);
                                                                                             
                                     
            if (want < 2 || (x + 3 * z) % 8 == 0)
                CHECK(it->second.second == meshHash(pack::indexedCell(gen::generateCell(w.plan(), c, want))));
        }
    CHECK(res.size() == inRange);

                                                                                    
    const glm::dvec2 east = start + glm::dvec2(1000.0, 0.0);
    settle(w, east, res);
    for (const auto& [xz, lodHash] : res) {
        const grid::CellCoord c{xz.first, xz.second};
        CHECK(cellDistance(c, east) <= kLodRange.back() + kHysteresis);
    }
    const grid::CellCoord here = grid::cellAt(east.x, east.y);
    CHECK(res.at({here.x, here.z}).first == 0);
    CHECK(w.stats().pending == 0);
}


TEST_CASE("flying fast leaves no hole: cells and far tiles stay till what replaces them is in") {
    World w(42, 4, true);
    Resident res;
    std::map<std::uint64_t, FarTile> far;
    const auto apply = [&](const World::Changes& ch) {
        for (const grid::CellCoord c : ch.evictions) REQUIRE(res.erase({c.x, c.z}) == 1);
        for (const CellMesh& m : ch.uploads) res[{m.cell.x, m.cell.z}] = {m.lod, 0};
        for (const FarTile& t : ch.farEvictions) REQUIRE(far.erase(t.key()) == 1);
        for (const FarMesh& m : ch.farUploads) far[m.tile.key()] = m.tile;
    };
    glm::dvec2 camera{100.0, -50.0};
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::minutes(3);
    while (!w.idle() && std::chrono::steady_clock::now() < deadline) {
        auto changes = w.update(camera, 1 << 22);
        apply(changes);
        if (changes.uploads.empty() && changes.farUploads.empty())
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    CAPTURE(w.stats().pending);
    REQUIRE(w.idle());
                                                                                            
    int holes = 0;
    for (int frame = 0; frame < 24; ++frame) {
        camera.x += frame < 12 ? -300.0 : 300.0;
        apply(w.update(camera, 1 << 22));
        const grid::CellCoord cc = grid::cellAt(camera.x, camera.y);
        for (int z = cc.z - 32; z <= cc.z + 32; ++z)
            for (int x = cc.x - 32; x <= cc.x + 32; ++x) {
                const grid::CellCoord c{x, z};
                if (!grid::inWorld(c) || cellDistance(c, camera) > 8000.0 || res.count({x, z})) continue;
                const glm::dvec2 mid = grid::cellOrigin(c) + grid::kCellSize * 0.5;
                bool covered = false;
                for (const auto& [k, t] : far) {
                    const glm::dvec2 o = t.origin(), d = mid - o;
                    covered = covered || (d.x >= 0 && d.y >= 0 && d.x < kFarTile[std::size_t(t.level)] && d.y < kFarTile[std::size_t(t.level)]);
                }
                holes += !covered;
            }
    }
    CHECK(holes == 0);
}

TEST_CASE("descent keeps far ground until the replacement cells finish uploading and fading") {
    struct SmallWorld final : WorldContent {
        const town::Plan& plan() const override { return plan42(); }
        grid::Bounds bounds() const override { return {glm::ivec2(8)}; }
        bool urban(glm::dvec2) const override { return false; }
        CellMesh makeCell(grid::CellCoord c, int lod) const override { return {c, lod, {}, {}}; }
        FarMesh makeFar(const FarTile& t) const override { return {t, {}}; }
    };
    World world(std::make_shared<SmallWorld>(), 2);
    const FarTile centre{0, 0, 0};
    const grid::CellCoord underCamera{0, 0};
    bool farCover = false, cellCover = false, uploadsComplete = false;
    const auto frame = [&](double height, std::size_t budget = 1 << 20) {
        const auto changes = world.update({128, 128}, budget, false, height,
                                         [&](grid::CellCoord) { return uploadsComplete; });
        for (const CellMesh& mesh : changes.uploads)
            if (mesh.cell == underCamera) cellCover = true;
        for (const auto cell : changes.evictions)
            if (cell == underCamera) cellCover = false;
        for (const FarMesh& mesh : changes.farUploads)
            if (mesh.tile.key() == centre.key()) farCover = true;
        for (const FarTile& tile : changes.farEvictions)
            if (tile.key() == centre.key()) farCover = false;
        std::this_thread::yield();
    };
    for (int i = 0; i < 20000 && !world.idle(); ++i) frame(5000.0);
    REQUIRE(world.idle());
    REQUIRE(farCover);

    for (int i = 0; i < 20000 && world.stats().resident[0] + world.stats().resident[1] + world.stats().resident[2] < 256; ++i)
        frame(0.0);
    REQUIRE(world.stats().resident[0] + world.stats().resident[1] + world.stats().resident[2] == 256);
    CHECK(farCover);
    CHECK_FALSE(world.idle());

    uploadsComplete = true;
    frame(0.0);
    CHECK_FALSE(farCover);
    REQUIRE(cellCover);

                                                                                          
    for (int i = 0; i < 80; ++i) {
        frame(5000.0, 0);
        CHECK((cellCover || farCover) == true);
    }
    frame(0.0, 0);
    CHECK(cellCover);
    CHECK_FALSE(farCover);
}

TEST_CASE("a second city plan controls the same seeded plots and building placements") {
    struct OpenSpacePlan final : town::CityPlan {
        mutable bool sawSuburb = false;
        float density(town::District district, grid::Zone, float) const override {
            if (district == town::District::Suburb) sawSuburb = true;
            return 0.0f;
        }
        BuildingWeights buildings(town::District, grid::Zone, BuildingWeights base) const override { return base; }
        float adjacency(town::District a, town::District b) const override {
            return town::defaultCityPlan().adjacency(a, b);
        }
    };
    const auto& base = plan42();
    const auto policy = std::make_shared<OpenSpacePlan>();
    town::Plan open(base.frame(), policy);
    CHECK(town::defaultCityPlan().adjacency(town::District::Rural, town::District::Downtown) == 0.0f);
    const auto& metro = base.metro().metros().front();
    const auto tile = town::layoutAt(metro.centre);
    const auto standard = base.layout(tile), custom = open.layout(tile);
    REQUIRE(standard);
    REQUIRE(custom);
    CHECK(standard->plots.size() == custom->plots.size());
    const auto cell = grid::cellAt(metro.centre.x, metro.centre.y);
    int baseline = 0, alternative = 0;
    for (int z = -2; z <= 2; ++z)
        for (int x = -2; x <= 2; ++x) {
            const grid::CellCoord sample{cell.x + x, cell.z + z};
            baseline += int(gen::planCell(base, sample).size());
            alternative += int(gen::planCell(open, sample).size());
        }
    CHECK(baseline > alternative);

    policy->sawSuburb = false;
    const auto mainland = town::layoutAt(base.island().mainCentre());
    for (int z = -32; z <= 32 && !policy->sawSuburb; ++z)
        for (int x = -32; x <= 32 && !policy->sawSuburb; ++x) {
            const auto tile = mainland + glm::ivec2(x, z);
            if (open.metro().tile(tile) || town::settlementDistrict(open, tile) != town::District::Suburb) continue;
            const auto layout = open.layout(tile);
            REQUIRE(layout != nullptr);
            for (const auto& plot : layout->plots) {
                gen::planCell(open, grid::cellAt(plot.centre.x, plot.centre.y));
                if (policy->sawSuburb) break;
            }
        }
    CHECK(policy->sawSuburb);
}
