#include "gen/tree.hpp"
#include "gen/tree_stem.hpp"
#include <map>
#include <array>
#include "gen/plants.hpp"
#include "gen/cell.hpp"
#include "gen/forest.hpp"
#include "gen/grass.hpp"
#include "gen/vegetation.hpp"
#include "shared_plan.hpp"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <tuple>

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
        CHECK(g.first == next);                                       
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
    REQUIRE(b.data.size() == a.data.size());                                
    for (std::size_t k = 0; k < a.data.size(); ++k) CHECK(a.data[k].yaw == b.data[k].yaw);
}

TEST_CASE("every plant model has a near mesh standing on the origin") {
    for (int m = 0; m < gen::kModelCount; ++m) {
        const std::vector<Vertex> v = gen::plantMesh(Model(m), 0);
        REQUIRE_FALSE(v.empty());
        float lo = 1e9f, hi = -1e9f;
        for (const Vertex& x : v) lo = std::min(lo, x.pos.y), hi = std::max(hi, x.pos.y);
        CHECK(lo < 0.05f);                        
        CHECK(lo > -1.0f);                           
        const bool tuft = Model(m) == Model::GrassA || Model(m) == Model::GrassB;
        const bool litter=Model(m)==Model::Brushwood || Model(m)==Model::PineLitter;
        CHECK(hi > (litter ? .06f : Model(m) == Model::CropHead ? 0.12f : tuft ? 0.22f : 0.3f));
        if (litter) CHECK(hi < .23f);
        CHECK(v.size() % 3 == 0);
        if (tuft) {
            REQUIRE(v.size() == gen::grassIndices(0.f).count);
            for (std::size_t i = 0; i < gen::grassIndices(gen::kGrassOuterEnd).count; ++i)
                CHECK(v[i].pos.z == doctest::Approx(.18f * (int(i / 6) - 1)));
            for (const auto& blade : v) CHECK((blade.windowId & 15u) == 11u);
            CHECK(gen::plantMesh(Model(m), 1).size() == 6);
        }
    }
}

TEST_CASE("garden plants are deterministic and keep off buildings" * doctest::test_suite("full")) {
    const town::Plan& plan = plan42();
    const grid::CellCoord cell = grid::cellAt(-1610.0, -804.0);                         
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
}

TEST_CASE("far trees: a LOD 2 cell holds its LOD 1 trees where they stand, and nothing else" * doctest::test_suite("full")) {
    const town::Plan& plan = plan42();
    std::size_t trees = 0;
    for (const grid::CellCoord cell : {grid::cellAt(-1830.0, 520.0), grid::cellAt(-1610.0, -804.0)}) {
        const gen::Instances one = gen::plantCell(plan, cell, 1), two = gen::plantCell(plan, cell, 2);
        std::vector<std::tuple<int, float, float, float, float>> a, b;
        for (const gen::InstanceGroup& g : one.groups)
            for (std::uint32_t i = g.first; i < g.first + g.count; ++i)
                if (gen::hasImpostor(g.model)) a.emplace_back(int(g.model), one.data[i].pos.x, one.data[i].pos.z, one.data[i].yaw, one.data[i].scale);
        for (const gen::InstanceGroup& g : two.groups)
            for (std::uint32_t i = g.first; i < g.first + g.count; ++i) {
                CHECK(gen::hasImpostor(g.model));                                            
                b.emplace_back(int(g.model), two.data[i].pos.x, two.data[i].pos.z, two.data[i].yaw, two.data[i].scale);
            }
        std::sort(a.begin(), a.end()), std::sort(b.begin(), b.end());
        CHECK(a == b);
        trees += b.size();
    }
    CHECK(trees > 100);
}

TEST_CASE("mid-distance trees retain the baked side and overhead silhouettes") {
    for (int m = 0; m < gen::kModelCount; ++m) {
        CAPTURE(m);
        const std::vector<Vertex> v = gen::plantMesh(Model(m), 2);
        if (!gen::hasImpostor(Model(m))) {
            CHECK(v.empty());
            continue;
        }
        REQUIRE(v.size() == 12);
        const gen::ImpostorFrame f = gen::impostorFrame(gen::plantMesh(Model(m), 0));
        float lo = 1e9f;
        for (const Vertex& x : v) {
            CHECK(gen::isCutout(x));
            CHECK(x.material == std::uint32_t(Material::Impostor));
            if (x.windowId & 1u) CHECK(std::max(std::abs(x.pos.x), std::abs(x.pos.z)) <= f.radius + 0.01f);
            else CHECK(std::abs(x.pos.x) <= f.radius * 1.6f);
            CHECK(x.pos.y <= f.top + 0.01f);
            lo = std::min(lo, x.pos.y);
        }
        CHECK(lo == f.bottom);
        for (std::size_t t = 0; t < v.size(); t += 3) {                                             
            const glm::vec3 n = glm::cross(v[t + 1].pos - v[t].pos, v[t + 2].pos - v[t].pos);
            CHECK(glm::dot(n, v[t].normal + v[t + 1].normal + v[t + 2].normal) > 0.0f);
        }
    }
}

TEST_CASE("streamed and distant forest terrain share the edge samples of canopy coverage") {
    const auto& plan = plan42();
    const grid::CellCoord cell{-24, 16}, east{cell.x + 1, cell.z};
    const auto sample = [&](grid::CellCoord c, float x) {
        std::vector<Vertex> ground;
        const auto origin = grid::cellOrigin(c);
        for (int z = 0; z <= int(grid::kCellSize); z += 32) {
            const auto p = origin + glm::dvec2(x, z);
            ground.push_back({{x, float(plan.island().ground(p)), float(z)}, {0, 1, 0},
                              {0, 0}, glm::vec3(1), std::uint32_t(Material::Ground), 0});
        }
        gen::tintGroundCover(ground, plan, c);
        return ground;
    };
    const auto west = sample(cell, float(grid::kCellSize)), next = sample(east, 0.0f);
    for (std::size_t i = 0; i < west.size(); ++i) {
        const auto p = grid::cellOrigin(east) + glm::dvec2(0, next[i].pos.z);
        CHECK(-west[i].uv.y == doctest::Approx(gen::canopyCoverage(plan, p)));
        CHECK(west[i].uv.y == next[i].uv.y);
    }
}

TEST_CASE("tree crowns keep off buildings, also over the cell edge" * doctest::test_suite("full")) {
    const town::Plan& plan = plan42();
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

TEST_CASE("forest grows on wild land, never on roads, plots or the beach" * doctest::test_suite("full")) {
    const town::Plan& plan = plan42();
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

TEST_CASE("forest: groves gather round a neighbourhood with gaps and spill out, never on crops" * doctest::test_suite("full")) {
    const town::Plan& plan = plan42();
    const glm::dvec2 at(-1610.0, -804.0);                           
    std::size_t hood = 0;
    for (std::size_t i = 0; i < plan.hoods().size(); ++i)
        if (glm::length(plan.hoods()[i].centre - at) < glm::length(plan.hoods()[hood].centre - at)) hood = i;
    const glm::dvec2 c = plan.hoods()[hood].centre;
    const double span = plan.hoods()[hood].reach + 220.0;
    int border = 0, bare = 0, full = 0, out = 0, spilled = 0, crops = 0;
    for (double z = -span; z <= span; z += 12.0)
        for (double x = -span; x <= span; x += 12.0) {
            const glm::dvec2 p = c + glm::dvec2(x, z);
            const town::Region r = plan.region(p);
            if (r.hood != int(hood) && r.hood >= 0) continue;
            if (plan.island().shore(p) < 200.0 || plan.island().ground(p) > 55.0) continue;                    
            const float d = gen::forestDensity(plan, p);
            bool crop = false;                                            
            if (r.hood < 0 && !r.green) {
                const town::Farm f = plan.farmAt(p);
                const glm::ivec2 field = f.fieldOf(p);
                crop = field == glm::ivec2(0) || town::cropOf(f, field) != town::Crop::Pasture;
                crops += crop && d > 0.0f;
            }
            if (r.edge < 15.0) {
                ++border;
                bare += d < 0.05f, full += d > 0.5f;
            } else if (r.hood < 0 && !crop && r.edge > 60.0 && r.edge < 160.0) {                              
                ++out;
                spilled += d > 0.5f;
            }
        }
    MESSAGE("border ", border, ": bare ", bare, ", full ", full, "; 60-160 m out ", out, ": in groves ", spilled);
    REQUIRE(border > 100);
    CHECK(bare > border / 6);                                           
    CHECK(full > border / 4);                             
    CHECK(spilled > out / 20);                                
    CHECK(spilled < out / 2);
    CHECK(crops == 0);
}

TEST_CASE("forest: stands of one species and age, an understorey and shrubby edges up close" * doctest::test_suite("full")) {
    const town::Plan& plan = plan42();
    const grid::CellCoord cell = grid::cellAt(-1360.0, -1000.0);                         
    std::vector<gen::Plant> near, far;
    gen::addForest(near, plan, cell, 0);
    gen::addForest(far, plan, cell, 1);
    const auto isBush = [](gen::Model m) { return int(m) >= gen::kFirstBush && int(m) < int(gen::Model::GrassA); };
    std::vector<const gen::Plant*> trees;
    int bushes = 0, saplings = 0;
    float lo = 9.0f, hi = 0.0f;
    for (const gen::Plant& p : near) {
        if (isBush(p.model)) {
            ++bushes;
            continue;
        }
        if (p.scale < 0.5f) {
            ++saplings;
            continue;
        }
        trees.push_back(&p);
        lo = std::min(lo, p.scale), hi = std::max(hi, p.scale);
    }
    REQUIRE(far.size()==near.size());
    for (std::size_t k=0;k<far.size();++k) {
        CHECK(far[k].pos==near[k].pos);
        CHECK(far[k].scale==near[k].scale);
        CHECK(far[k].model==near[k].model);
    }
    int pairs = 0, same = 0;
    for (std::size_t i = 0; i < trees.size(); ++i)
        for (std::size_t j = i + 1; j < trees.size(); ++j)
            if (glm::distance(trees[i]->pos, trees[j]->pos) < 15.0f) ++pairs, same += trees[i]->model == trees[j]->model;
    MESSAGE(trees.size(), " trees (scale ", lo, "-", hi, "), ", saplings, " saplings, ", bushes, " bushes; neighbours alike ",
            same, "/", pairs);
    REQUIRE(trees.size() > 100);
    CHECK(same > pairs / 2);                                                    
    CHECK(lo < 0.7f);                        
    CHECK(hi > 1.2f);                                  
    CHECK(saplings > 20);
    CHECK(bushes > int(trees.size()) / 4);
}

TEST_CASE("grass covers LOD 0 lawns, off the roads, on the ground, never further out" * doctest::test_suite("full")) {
    const town::Plan& plan = plan42();
    const grid::CellCoord cell = grid::cellAt(-1610.0, -804.0);
    const auto grass = [](const gen::Instances& in) {
        return std::count_if(in.groups.begin(), in.groups.end(),
                             [](const gen::InstanceGroup& g) { return gen::isGrass(g.model); });
    };
    CHECK(grass(gen::plantCell(plan, cell, 1)) == 0);
    std::vector<const town::Road*> roads;
    const auto nearby = plan.roadsNear(cell, 32.0);
    for (const auto& ref : nearby.roads) roads.push_back(ref.road);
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

TEST_CASE("trees: detailed trunks near and sparse textured crowns at middle distance") {
    for (const Model m : {Model::BroadleafA, Model::LiveOakA, Model::PineA})
        for (int lod : {0, 1}) {
            int cards = 0, solid = 0;
            for (const Vertex& v : gen::plantMesh(m, lod)) (gen::isCutout(v) ? cards : solid) += 1;
            CHECK(cards > 0);
            if (lod == 0) CHECK(solid > 0);
            else { CHECK(solid == 0); CHECK(cards == 12); }
        }
    for (int m = int(Model::Sedan); m < gen::kModelCount; ++m)
        for (const Vertex& v : gen::plantMesh(Model(m), 0)) CHECK_FALSE(gen::isCutout(v));
    CHECK(gen::plantMesh(Model::BroadleafA, 1).size() < gen::plantMesh(Model::BroadleafA, 0).size());                        
}

TEST_CASE("tree middle LOD stays lighter while close stems have more geometry") {
    for (int i = 0; i < gen::kFirstBush; ++i) {
        const auto near = gen::plantMesh(Model(i), 0), mid = gen::plantMesh(Model(i), 1);
        CHECK(mid.size() < near.size());
        CHECK(gen::plantMesh(Model(i), 2).size() == 12);
        const auto bark = [](const auto& mesh) { return std::count_if(mesh.begin(), mesh.end(),
            [](const Vertex& v) { return v.material == std::uint32_t(Material::Bark); }); };
        CHECK(bark(near) > 2 * bark(mid));
        for (const auto& v : mid) CHECK(glm::length(v.normal) == doctest::Approx(1.0f).epsilon(0.01));
    }
}

TEST_CASE("curved stems share every interior ring edge") {
    std::vector<Vertex> mesh;
    gen::plant::detailedStem(mesh, {0, -.4f, 0}, {.4f, 5, .3f}, .4f, .08f,
                            {Material::Bark, {1, 1, 1}, 0});
    using Point = std::array<int, 3>;
    std::map<std::pair<Point, Point>, int> edges;
    const auto key = [](glm::vec3 p) { return Point{int(std::round(p.x * 100000)),
        int(std::round(p.y * 100000)), int(std::round(p.z * 100000))}; };
    for (std::size_t i = 0; i < 1200; i += 3)
        for (int j = 0; j < 3; ++j) {
            auto a = key(mesh[i + j].pos), b = key(mesh[i + (j + 1) % 3].pos);
            if (b < a) std::swap(a, b);
            ++edges[{a, b}];
        }
    int boundary = 0;
    for (const auto& [edge, count] : edges) { CHECK(count <= 2); boundary += count == 1; }
    CHECK(boundary == 40);                                                    
}
TEST_CASE("pine bark stays inside its terminal foliage") {
    for (auto model : {Model::PineA, Model::PineB, Model::PineC}) {
        float bark = -1e9f, leaves = -1e9f;
        for (const auto& v : gen::plantMesh(model, 0))
            (v.material == std::uint32_t(Material::Bark) ? bark : leaves) =
                std::max(v.pos.y, v.material == std::uint32_t(Material::Bark) ? bark : leaves);
        CHECK(bark < leaves - .2f);
    }
}

TEST_CASE("live oak crowns have half their original horizontal radius") {
    for (const int seed : {21, 22}) {
        const auto original = gen::impostorFrame(gen::liveOak(seed));
        const auto narrowed = gen::impostorFrame(gen::plantMesh(seed == 21 ? Model::LiveOakA : Model::LiveOakB, 0));
        CHECK(narrowed.radius == doctest::Approx(original.radius * .5f));
        CHECK(narrowed.top == doctest::Approx(original.top));
    }
}

TEST_CASE("field crops retain cheap cards in the middle LOD") {
    for (auto model : {Model::CropStalks, Model::CropHead}) {
        const auto near = gen::plantMesh(model,0), middle = gen::plantMesh(model,1);
        CHECK_FALSE(middle.empty()); CHECK(middle.size() < near.size());
        for (const auto& v : middle) CHECK((v.windowId & 32u) != 0u);
    }
}

TEST_CASE("slim street lights retain a downward facing lens at both distances") {
    for (int lod : {0,1}) {
        int lit=0;
        for (const auto& v : gen::plantMesh(Model::Lantern,lod)) {
            CHECK(std::abs(v.pos.x)<(v.pos.y<4.7f ? .11f : .17f));
            if (Material(v.material)==Material::Lamp && v.normal.y<-.9f && v.pos.z>.8f) ++lit;
        }
        CHECK(lit>=18);
    }
}
