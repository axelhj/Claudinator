#include "gen/plants.hpp"
#include "gen/cell.hpp"
#include "gen/forest.hpp"
#include "gen/grass.hpp"
#include "gen/vegetation.hpp"

#include <doctest.h>

#include <algorithm>
#include <cmath>

using gen::Model;
using gen::Plant;

TEST_CASE("packPlants groups each model per chunk, every plant once") {
    std::vector<Plant> plants;
    for (int i = 0; i < 40; ++i)
        plants.push_back({Model(i % gen::kModelCount), {float(i * 13 % 256), 1.0f, float(i * 29 % 256)},
                          0.1f * float(i), 1.0f + 0.01f * float(i), glm::vec3(1.0f)});
    const gen::Instances a = gen::packPlants(plants);
    std::vector<Plant> reversed(plants.rbegin(), plants.rend());
    const gen::Instances b = gen::packPlants(reversed);
    REQUIRE(a.data.size() == plants.size());
    std::uint32_t next = 0;
    for (const gen::InstanceGroup& g : a.groups) {
        CHECK(g.first == next);  // groups are contiguous and in order
        next += g.count;
        for (std::uint32_t k = g.first; k < g.first + g.count; ++k) {
            const gen::Instance& in = a.data[k];
            CHECK(std::floor(in.pos.x / gen::kPlantChunk) == std::floor(g.lo.x / gen::kPlantChunk));
            CHECK(in.pos.x >= g.lo.x);
            CHECK(in.pos.z <= g.hi.z);
            CHECK(in.scale <= g.maxScale);
        }
    }
    CHECK(next == a.data.size());
    REQUIRE(b.data.size() == a.data.size());  // input order does not matter
    for (std::size_t k = 0; k < a.data.size(); ++k) CHECK(a.data[k].yaw == b.data[k].yaw);
}

TEST_CASE("every plant model has a near mesh standing on the origin") {
    for (int m = 0; m < gen::kModelCount; ++m) {
        const std::vector<Vertex> v = gen::plantMesh(Model(m), 0);
        REQUIRE_FALSE(v.empty());
        float lo = 1e9f, hi = -1e9f;
        for (const Vertex& x : v) lo = std::min(lo, x.pos.y), hi = std::max(hi, x.pos.y);
        CHECK(lo < 0.05f);   // reaches the ground
        CHECK(lo > -1.0f);   // sunk a little at most
        CHECK(hi > 0.3f);
        CHECK(v.size() % 3 == 0);
    }
}

TEST_CASE("garden plants are deterministic and keep off buildings") {
    const town::Plan plan(42);
    const grid::CellCoord cell = grid::cellAt(-1610.0, -804.0);  // a residential street
    const gen::Instances a = gen::plantCell(plan, cell, 0), b = gen::plantCell(plan, cell, 0);
    REQUIRE(a.data.size() > 10);
    REQUIRE(a.data.size() == b.data.size());
    for (std::size_t k = 0; k < a.data.size(); ++k) CHECK(a.data[k].pos == b.data[k].pos);
    for (const gen::Placement& p : gen::planCell(plan, cell))
        for (const gen::Instance& in : a.data) {
            const glm::vec2 d = glm::vec2(in.pos.x, in.pos.z) - p.centre;
            const glm::vec2 l(glm::dot(d, glm::vec2(p.forward.y, -p.forward.x)), glm::dot(d, p.forward));
            CHECK_FALSE((glm::all(glm::greaterThan(l, p.footprint.min)) &&
                         glm::all(glm::lessThan(l, p.footprint.max))));
        }
    CHECK(gen::plantCell(plan, cell, 2).empty());
}

TEST_CASE("tree crowns keep off buildings, also over the cell edge") {
    const town::Plan plan(42);
    int trees = 0, small = 0;
    for (const grid::CellCoord cell : {grid::cellAt(-1610.0, -804.0), grid::cellAt(-150.0, -200.0), grid::cellAt(10.0, -300.0)}) {
        std::vector<gen::Placement> near;
        const glm::dvec2 o = grid::cellOrigin(cell);
        for (int dz = -1; dz <= 1; ++dz)
            for (int dx = -1; dx <= 1; ++dx)
                for (gen::Placement p : gen::planCell(plan, {cell.x + dx, cell.z + dz})) {
                    p.centre += glm::vec2(grid::cellOrigin({cell.x + dx, cell.z + dz}) - o);
                    near.push_back(p);
                }
        const gen::Instances in = gen::plantCell(plan, cell, 0);
        for (const gen::InstanceGroup& g : in.groups) {
            if (gen::crownReach(g.model) <= 0.0f) continue;
            for (std::uint32_t k = g.first; k < g.first + g.count; ++k) {
                const gen::Instance& t = in.data[k];
                const float reach = gen::crownReach(g.model) * t.scale;
                ++trees, small += t.scale < 0.6f ? 1 : 0;
                CHECK(t.scale >= 0.3f);
                for (const gen::Placement& p : near) {
                    const glm::vec2 d = glm::vec2(t.pos.x, t.pos.z) - p.centre;
                    const glm::vec2 l(glm::dot(d, glm::vec2(p.forward.y, -p.forward.x)), glm::dot(d, p.forward));
                    const glm::vec2 out = glm::max(glm::max(p.footprint.min - l, l - p.footprint.max), glm::vec2(0.0f));
                    CHECK(glm::length(out) >= reach + gen::kCrownGap - 0.01f);
                }
            }
        }
    }
    MESSAGE(trees << " trees, " << small << " under 0.6 scale");
    CHECK(trees > 50);
}

TEST_CASE("forest grows on wild land, never on roads, plots or the beach") {
    const town::Plan plan(42);
    std::size_t trees = 0;
    for (const grid::CellCoord cell : {grid::cellAt(-1830.0, 520.0), grid::cellAt(-1610.0, -804.0)}) {
        std::vector<gen::Plant> out;
        gen::addForest(out, plan, cell, 1);
        trees += out.size();
        const glm::dvec2 o = grid::cellOrigin(cell);
        for (const gen::Plant& p : out) {
            const glm::dvec2 w = o + glm::dvec2(p.pos.x, p.pos.z);
            CHECK(grid::cellAt(w.x, w.y) == cell);
            CHECK(plan.island().ground(w) >= 2.5);
            bool clear = true;
            for (const town::Road& r : plan.roads().roads)
                for (std::size_t k = 1; k < r.pts.size(); ++k)
                    clear = clear && town::segmentDistance(w, r.pts[k - 1], r.pts[k]) > r.halfCorridor();
            CHECK(clear);
        }
    }
    CHECK(trees > 100);
}

TEST_CASE("grass covers LOD 0 lawns, off the roads, on the ground, never further out") {
    const town::Plan plan(42);
    const grid::CellCoord cell = grid::cellAt(-1610.0, -804.0);
    const auto grass = [](const gen::Instances& in) {
        return std::count_if(in.groups.begin(), in.groups.end(),
                             [](const gen::InstanceGroup& g) { return gen::isGrass(g.model); });
    };
    CHECK(grass(gen::plantCell(plan, cell, 1)) == 0);
    std::vector<const town::Road*> roads;
    for (const town::Road& r : plan.roads().roads) roads.push_back(&r);
    std::vector<gen::Plant> out;
    gen::addGrass(out, plan, cell, roads, gen::planCell(plan, cell));
    CHECK(out.size() > 5000);
    const glm::dvec2 o = grid::cellOrigin(cell);
    for (std::size_t k = 0; k < out.size(); k += 7) {
        const gen::Plant& p = out[k];
        const glm::dvec2 w = o + glm::dvec2(p.pos.x, p.pos.z);
        CHECK(gen::isGrass(p.model));
        CHECK(std::abs(double(p.pos.y) - plan.island().ground(w)) < 0.6);
        bool clear = true;
        for (const town::Road* r : roads)
            for (std::size_t i = 1; i < r->pts.size(); ++i)
                clear = clear && town::segmentDistance(w, r->pts[i - 1], r->pts[i]) > r->halfCorridor();
        CHECK(clear);
    }
}

TEST_CASE("trees: cut-out leaves over an opaque trunk near, round dark cores far") {
    for (const Model m : {Model::BroadleafA, Model::LiveOakA, Model::PineA})
        for (int lod : {0, 1}) {
            int cards = 0, solid = 0;
            for (const Vertex& v : gen::plantMesh(m, lod)) (gen::isCutout(v) ? cards : solid) += 1;
            CHECK(cards > 0);
            CHECK(solid > 0);
        }
    for (int m = int(Model::Sedan); m < gen::kModelCount; ++m)
        for (const Vertex& v : gen::plantMesh(Model(m), 0)) CHECK_FALSE(gen::isCutout(v));
    CHECK(gen::plantMesh(Model::BroadleafA, 1).size() < 3 * 250);  // a far tree is cheap
}
