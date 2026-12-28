#include "crop_checks.hpp"
#include "gen/field_mesh.hpp"
#include "gen/grass.hpp"
#include "gen/far_terrain.hpp"
#include <glm/gtc/packing.hpp>
#include "shared_plan.hpp"
#include <doctest.h>
#include <algorithm>
#include <set>

TEST_CASE("crop road filtering matches exhaustive distances across cell boundaries") {
    town::Road a, b, distant;
    a.width = 8.0; a.pts = {{-10, 4}, {270, 4}};
    b.width = 6.0; b.pts = {{255, -30}, {255, 290}};
    distant.pts = {{800, 900}, {900, 800}};
    const std::vector<const town::Road*> roads{&a, &b, &distant};
    const auto candidates = crop_checks::nearby(roads, {0, 0});
    REQUIRE(candidates.size() == 2);
    for (int z = 0; z <= 256; z += 4)
        for (int x = 0; x <= 256; x += 4) {
            const glm::dvec2 p(x, z);
            bool exhaustive = true;
            for (const auto* r : roads)
                for (std::size_t k = 1; k < r->pts.size(); ++k)
                    exhaustive = exhaustive && town::segmentDistance(p, r->pts[k - 1], r->pts[k]) > r->halfCorridor();
            CHECK(crop_checks::clear(p, candidates) == exhaustive);
        }
    CHECK_FALSE(crop_checks::clear({128, 4}, candidates));
    CHECK_FALSE(crop_checks::clear({256, 100}, candidates));
    CHECK(crop_checks::clear({128, 100}, candidates));
}

TEST_CASE("near terrain keeps the far field tint at the handoff") {
    const auto& plan = plan42();
    constexpr double pitch = world::kFarTile[0] / world::kFarQuads;
    const int steps = int(grid::kCellSize / pitch);
    for (const auto& track : plan.tracks()) {
        const auto p = track.pts.back();
        const auto cell = grid::cellAt(p.x, p.y);
        const auto origin = grid::cellOrigin(cell);
        for (int z = 0; z <= steps; ++z)
            for (int x = 0; x <= steps; ++x) {
                const glm::dvec2 local = glm::dvec2(x, z) * pitch;
                const auto tint = world::farCropTint(plan, origin + local);
                if (!tint) continue;
                std::vector<Vertex> ground{{{float(local.x), 0.0f, float(local.y)}, {0, 1, 0}, {},
                                             glm::vec3(1), std::uint32_t(Material::Ground), 0}};
                gen::markFieldBackdrop(ground, plan, cell);
                REQUIRE(ground.front().windowId != 0);
                const auto decoded = glm::vec3(glm::unpackUnorm4x8(ground.front().windowId)) * 4.0f;
                CHECK(glm::length(decoded - *tint) < .02f);
                CHECK(ground.front().color == glm::vec3(1));
                return;
            }
    }
    FAIL("No farm crop sample found");
}

namespace {
void checkCrops(bool exhaustive) {
    const town::Plan& plan = plan42();
    std::vector<const town::Road*> roads;
    for (const town::Road& r : plan.roads().roads) roads.push_back(&r);
    int heads = 0, stalks = 0;
    std::size_t checked = 0, blocked = 0, offRow = 0, nearRoad = 0;
    std::set<std::pair<int, int>> seen;
    int tried = 0;
    glm::dvec2 firstFailure(0.0);

    for (const auto& track : plan.tracks()) {
        if (tried >= 64 || (heads > 0 && stalks > 0 && nearRoad > 0)) break;
        REQUIRE_FALSE(track.pts.empty());
        const auto at = track.pts.back();
        const grid::CellCoord cell = grid::cellAt(at.x, at.y);
        if (!seen.insert({cell.x, cell.z}).second) continue;
        ++tried;
        const glm::dvec2 o = grid::cellOrigin(cell);
        std::vector<gen::CropField> fields;
        gen::forEachField(plan, cell, [&](const gen::CropField& f) { fields.push_back(f); });
        std::vector<gen::Plant> plants;
        const auto start = std::chrono::steady_clock::now();
        gen::addCropPlants(plants, plan, cell, roads);
        const auto generated = std::chrono::steady_clock::now();
        const auto segments = crop_checks::nearby(roads, cell);
        const std::size_t stride = exhaustive ? 1 : std::max(std::size_t(1), (plants.size() + 255) / 256);
        for (std::size_t i = 0; i < plants.size(); i += stride) {
            const auto& p = plants[i];
            ++checked;
            const glm::dvec2 w = o + glm::dvec2(p.pos.x, p.pos.z);
            if (!crop_checks::clear(w, segments)) {
                if (blocked++ == 0) firstFailure = w;
            }
            nearRoad += std::any_of(segments.begin(), segments.end(), [&](const auto& segment) {
                return town::segmentDistance(w, segment.a, segment.b) < segment.half + 40.0;
            });
            bool onRow = false;
            for (const gen::CropField& f : fields) {
                const double u = glm::dot(w - f.site, f.across) / gen::kCropRow;
                onRow = onRow || (std::abs(u - std::round(u)) < 0.1 && (f.crop == town::Crop::Greens) == (p.model == gen::Model::CropHead));
            }
            offRow += !onRow;
            (p.model == gen::Model::CropHead ? heads : stalks)++;
        }
        if (std::getenv("TOWN_TEST_METRICS"))
            std::cerr << "crop plants=" << plants.size() << " candidates=" << segments.size()
                      << " generation_seconds=" << std::chrono::duration<double>(generated - start).count()
                      << " validation_seconds=" << std::chrono::duration<double>(std::chrono::steady_clock::now() - generated).count()
                      << " sampled=" << (plants.size() + stride - 1) / stride << std::endl;
    }
    MESSAGE(heads << " heads, " << stalks << " stalk clumps");
    CAPTURE(firstFailure.x);
    CAPTURE(firstFailure.y);
    CHECK(blocked == 0);
    CHECK(offRow == 0);
    CHECK(checked > 0);
    CHECK(heads > 0);
    CHECK(stalks > 0);
    CHECK(nearRoad > 0);
}

}
TEST_CASE("crop plants: representative rows and road crossings") { checkCrops(false); }
TEST_CASE("crop plants: all generated plants avoid roads and follow rows" * doctest::test_suite("full")) {
    checkCrops(true);
}

TEST_CASE("compact farm subdivisions and large oblique parcels share economical boundaries") {
    double smallest = 1e9, largest = 0.0;
    int smallSquares = 0, smallPolygons = 0, largeFields = 0, concave = 0;
    for (int z = -12; z <= 12; ++z) {
        for (int x = -12; x <= 12; ++x) {
            const auto farm = town::farm(42, x, z);
            const auto parcel = farm.parcel({1, -1});
            REQUIRE(parcel.size() >= 3);
            const auto c = farm.nucleus({1,-1});
            CHECK(farm.contains({1,-1},farm.pos(c.x,c.y)));
            CHECK_FALSE(farm.contains({1,-1},farm.site));
            bool inward = false;
            double area = 0.0;
            for (std::size_t k = 0; k < parcel.size(); ++k) {
                const auto a = parcel[k] - farm.site, b = parcel[(k + 1) % parcel.size()] - farm.site;
                const auto c2 = parcel[(k+2)%parcel.size()] - farm.site;
                inward |= (b.x-a.x)*(c2.y-b.y) - (b.y-a.y)*(c2.x-b.x) < -20.;
                area += a.x * b.y - a.y * b.x;
            }
            concave += inward;
            if (farm.surveyed()) {
                auto next = farm.parcel({2,-1});
                CHECK(farm.fieldOf(parcel[1]) == glm::ivec2(1,-1));
                CHECK(farm.fieldOf(next[0]) == glm::ivec2(2,-1));
                const auto gap = glm::distance(parcel[1], next[0]);
                CHECK(gap > 0.);
                CHECK(gap < 1.41);
            }
            CHECK(parcel.size() <= 15);
            if (area < 9800. && std::abs(farm.field.x-farm.field.y) < 5.) {
                smallSquares += parcel.size() == 4 && std::abs(glm::dot(parcel[1]-parcel[0], parcel[2]-parcel[1])) < .01;
                smallPolygons += parcel.size() >= 5;
            }
            largeFields += area > 80000. && parcel.size() >= 5;
            smallest = std::min(smallest, area);
            largest = std::max(largest, area);
        }
    }
    CHECK(smallest > 1e3);
    CHECK(largest > smallest * 30);
    CHECK(concave == 0);
    CHECK(smallSquares > 10);
    CHECK(smallPolygons > 0);
    CHECK(largeFields > 10);
}

TEST_CASE("grass returns to unused farm parcels without invading planted crops") {
    const auto& plan = plan42();
    int restored = 0, covered = 0;
    for (const auto cell : {grid::cellAt(-1400., -426.), grid::cellAt(-1610., -804.)}) {
        const auto origin = grid::cellOrigin(cell);
        const auto nearby = plan.roadsNear(cell, 88.);
        std::vector<const town::Road*> roads;
        for (const auto& ref : nearby.roads) roads.push_back(ref.road);
        std::vector<gen::Plant> plants;
        std::vector<gen::CropField> planted;
        gen::addCropPlants(plants, plan, cell, roads, &planted);
        const auto first = plants.size();
        gen::addGrass(plants, plan, cell, roads, gen::planCell(plan, cell), &planted);
        for (auto k = first; k < plants.size(); k += 19) {
            const auto& tuft = plants[k];
            if (!gen::plantedGrass(tuft.model)) continue;
            const auto p = origin + glm::dvec2(tuft.pos.x, tuft.pos.z);
            covered += std::any_of(planted.begin(), planted.end(), [&](const auto& field) {
                return town::insideParcel(field.poly, p);
            });
            if (!plan.farmland(p, false)) continue;
            const auto farm = plan.farmAt(p);
            const auto id = farm.fieldOf(p);
            restored += town::cropOf(farm, id) != town::Crop::Pasture && farm.contains(id, p);
        }
        MESSAGE("crop fields=" << planted.size() << " grass=" << plants.size() - first
                << " recovered samples so far=" << restored);
    }
    CHECK(covered == 0);
    CHECK(restored > 0);
}
