#include "gen/airfield.hpp"
#include "gen/cell.hpp"
#include "gen/forest.hpp"
#include "gen/far_terrain.hpp"
#include "gen/terrain_drape.hpp"
#include "gen/terrain_mesh.hpp"
#include "feature_plan.hpp"
#include "vertex_pack.hpp"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <map>

using namespace gen;

namespace {

std::map<float, float> edgeHeights(const std::vector<Vertex>& v, float edgeX) {
    std::map<float, float> out;
    for (const Vertex& p : v)
        if (p.pos.x == edgeX) {
            auto [it, fresh] = out.try_emplace(p.pos.z, p.pos.y);
            if (!fresh) it->second = std::max(it->second, p.pos.y);
        }
    return out;
}

}              

TEST_CASE("refined mountain edges follow the adjacent coarse tile") {
    terrain::Island island(42);
    island.placeMassif();
    const auto origin = island.massif().summit;
    std::vector<Vertex> fine, coarse;
    addTerrainPatch(fine, island, origin, 1024, 16, 20, 0, nullptr, false, nullptr, 4);
    addTerrainPatch(coarse, island, origin + glm::dvec2(1024, 0), 1024, 4, 20, 0);
    const auto edge = edgeHeights(fine, 1024), neighbour = edgeHeights(coarse, 0);
    REQUIRE(edge.size() == 17);
    REQUIRE(neighbour.size() == 5);
    for (const auto& [z, y] : edge) {
        const float base = std::min(768.f, 256.f * std::floor(z / 256.f));
        CHECK(y == doctest::Approx(glm::mix(neighbour.at(base), neighbour.at(base + 256.f), (z - base) / 256.f)));
    }
}

TEST_CASE("a ridge entering at the middle of a cell edge receives the steep terrain mesh") {
    terrain::Island land(42);
    land.setGroundProfile([](std::uint64_t, glm::dvec2 p) {
        const auto d = (p - glm::dvec2(128., 0.)) / glm::dvec2(16., 80.);
        return 100. + 120. * std::exp(-glm::dot(d, d));
    });
    for (int lod = 0; lod < 3; ++lod) {
        CHECK(cellTerrainQuads(land, {0, 0}, lod) == (64 >> lod));
        CHECK(cellTerrainQuads(land, {2, 0}, lod) == terrainQuads(lod));
    }
}

TEST_CASE("terrain mesh: a tilted high plateau keeps the lowland triangle budget") {
    terrain::Island land(42);
    land.setGroundProfile([](std::uint64_t, glm::dvec2 p) { return 2110.+.21*p.x-.15*p.y; });
    for (int lod=0;lod<3;++lod) {
        CHECK(cellTerrainQuads(land,{0,0},lod)==terrainQuads(lod));
        CHECK(world::farTerrainQuads(land,{lod,0,0})==world::kFarQuads);
    }
}

TEST_CASE("distant coastal ridges follow actual crest heights and stitch to coarse neighbours") {
    const terrain::Island land(42);
    const world::FarTile ridge{0, -2, 1};
    const int n = world::farTerrainQuads(land, ridge);
    REQUIRE(n >= 128);
    CHECK(world::farTerrainQuads(land, {1, -1, 0}) >= 64);
    CHECK(world::farTerrainQuads(land, {2, -1, 0}) >= 64);
    const double size = world::kFarTile[0];
    std::vector<Vertex> mesh;
    TerrainSurface surface(mesh, n, size);
    addTerrainPatch(mesh, land, ridge.origin(), size, n, 60.f, 0., nullptr, true, &surface, 1, false, 8.);
    double area = 0.;
    std::size_t extra = 0;
    for (std::size_t k = 0; k < surface.quadOffsets.back(); k += 3) {
        const auto a = mesh[k].pos, b = mesh[k + 1].pos, c = mesh[k + 2].pos;
        const double twice = glm::cross(b - a, c - a).y;
        REQUIRE(twice > 0.);
        area += .5 * twice;
        const auto q = glm::dvec2(a.x, a.z) / surface.step;
        if (glm::fract(q) != glm::dvec2(.5)) continue;
        const auto at = ridge.origin() + glm::dvec2(a.x, a.z);
        CHECK(std::abs(a.y - land.ground(at)) < .001);
        ++extra;
    }
    CHECK(area == doctest::Approx(size * size));
    CHECK(extra > 50);
    const double span = world::kFarTile[1];
    const auto origin = glm::dvec2(-span, 0.);
    std::vector<Vertex> left, right;
    addTerrainPatch(left, land, origin, span, 32, 60.f, 0., nullptr, false, nullptr, 1, false, 64.);
    addTerrainPatch(right, land, {0., 0.}, span, 128, 60.f, 0., nullptr, false, nullptr, 1, false, 64.);
    const auto edge = edgeHeights(left, float(span));
    CHECK(edge.size() == 129);
    CHECK(edge == edgeHeights(right, 0.f));
}

TEST_CASE("near steep cells refine the crest to 2 metres with the same heights for grass and physics") {
    terrain::Island island(42);
    island.placeMassif();
    const auto summit = island.massif().summit;
    const auto cell = grid::cellAt(summit.x, summit.y);
    const int n = cellTerrainQuads(island, cell, 0);
    REQUIRE(n == 128);
    CHECK(cellTerrainQuads(island, cell, 1) == 64);
    CHECK(cellTerrainQuads(island, cell, 2) == 32);
    CHECK(cellTerrainQuads(island, {0, 0}, 0) == terrainQuads(0));
    std::vector<Vertex> ground;
    TerrainSurface surface(ground, terrainQuads(0), grid::kCellSize);
    addTerrain(ground, island, cell, 0, nullptr, &surface);
    REQUIRE(surface.n == n);
    REQUIRE(surface.step == 2.);
    REQUIRE(surface.quadOffsets.size() == std::size_t(n*n + 1));
    const GroundGrid roots(island, grid::cellOrigin(cell), surface.step, n, 4, 0);
    bool match = true;
    for (std::size_t i = 0; i < surface.quadOffsets.back(); ++i) {
        const auto p = ground[i].pos;
        match &= p.y == float(roots(int(p.x / 2.f), int(p.z / 2.f)));
    }
    CHECK(match);
    for (int lod : {0,1}) {
        std::vector<Vertex> fine;
        addTerrain(fine,island,cell,lod);
        const int steps=n>>lod;
        const float spacing=grid::kCellSize/steps;
        const GroundGrid parent(island,grid::cellOrigin(cell),2*spacing,steps/2,std::max(1,steps/64),0);
        for (std::size_t k=0;k<std::size_t(6*steps*steps);++k) {
            const auto v=fine[k];
            const int i=int(v.pos.x/spacing),j=int(v.pos.z/spacing);
            REQUIRE((v.windowId>>28)==6u);
            const float dy=(int((v.windowId>>16)&4095u)-2048)/32.f;
            if (!i || !j || i==steps || j==steps) CHECK(dy==0.f);
            else {
                const double target=.5*(parent(i/2,(j+1)/2)+parent((i+1)/2,j/2));
                CHECK(std::abs(v.pos.y+dy-target)<.017);
            }
        }
    }
}

TEST_CASE("hillside study: finer meshes meet the regular cell along all four edges") {
    terrain::Island island(42);
    island.placeMassif();
    const auto o = island.massif().summit;
    constexpr int size = int(grid::kCellSize);
    for (int step : {8, 4, 2}) {
        std::vector<Vertex> patch;
        addTerrainPatch(patch, island, o, size, size / step, 3, 0, nullptr, true, nullptr, 8 / step);
        const int n = size / step;
        REQUIRE(patch.size() == std::size_t(n * n * 6 + n * 24));
        for (int side : {0, 1}) {
            for (float x : {0.f, float(size)}) {
                const auto edge = edgeHeights(patch, x);
                REQUIRE(edge.size() == std::size_t(n + 1));
                const auto height = [&](double z) {
                    return island.ground(o + (side ? glm::dvec2(z, x) : glm::dvec2(x, z)));
                };
                for (auto [z, y] : edge) {
                    const double a = std::min(double(size - 8), 8. * std::floor(z / 8.));
                    CHECK(y == doctest::Approx(glm::mix(height(a), height(a + 8.), (z - a) / 8.)));
                }
            }
            for (auto& vertex : patch) std::swap(vertex.pos.x, vertex.pos.z);
        }
    }
}

TEST_CASE("terrain mesh: overlays follow the actual terrain triangles on a stitched quad") {
    const terrain::Island island(42);
    std::vector<Vertex> v;
    TerrainSurface surface(v, terrainQuads(2), grid::kCellSize);
    addTerrain(v, island, {-3, 2}, 2, nullptr, &surface);
    REQUIRE_FALSE(v.empty());
    REQUIRE(surface.quadOffsets[1] > 6);
    const std::size_t start = v.size();
    const float lift = .3f;
    drape::polygon(v, surface, {{0, 0}, {0, 32}, {32, 32}, {32, 0}}, lift,
                   [](glm::dvec2 p, double y, glm::vec3 normal) {
                       return Vertex{{float(p.x), float(y), float(p.y)}, normal, {}, {}, 0, 0};
                   });
    for (std::size_t k = 0; k < surface.quadOffsets[1]; ++k) {
        const auto p = v[k].pos;
        const auto matched = [&](const Vertex& q) {
            return q.pos.x == p.x && q.pos.z == p.z && std::abs(q.pos.y - p.y - lift) < .001f;
        };
        CHECK(std::any_of(v.begin() + std::ptrdiff_t(start), v.end(), matched));
    }
}

TEST_CASE("airfield tarmac covers the same area in each cell at every detail level") {
    const auto& plan = featurePlan42();
    const auto& fields = plan.airfields();
    for (bool military : {false, true}) {
        CAPTURE(military);
        const auto field = std::find_if(fields.begin(), fields.end(), [&](const town::Airfield& a) {
            return military ? a.military : town::largeAirport(a);
        });
        REQUIRE(field != fields.end());
        const auto& a = *field;
        const double reach = a.length * .5 + a.apronTo();
        const auto lo = grid::cellAt(a.centre.x - reach, a.centre.y - reach);
        const auto hi = grid::cellAt(a.centre.x + reach, a.centre.y + reach);
        double total = 0.;
        for (int z = lo.z; z <= hi.z; ++z) for (int x = lo.x; x <= hi.x; ++x) {
            const grid::CellCoord cell{x, z};
            if (!a.paved(grid::cellOrigin(cell) + grid::kCellSize * .5, grid::kCellSize * .71)) continue;
            CAPTURE(x);
            CAPTURE(z);
            double reference = 0.;
            for (int lod = 0; lod < kLodCount; ++lod) {
                CAPTURE(lod);
                std::vector<Vertex> ground, mesh;
                TerrainSurface surface(ground, terrainQuads(lod), grid::kCellSize);
                if (lod >= 2) addTerrain(ground, plan.island(), cell, lod, nullptr, &surface);
                addAirfields(mesh, plan, cell, lod, &surface);
                double area = 0.;
                std::size_t count = 0;
                bool inside = true;
                for (std::size_t i = 0; i + 2 < mesh.size(); i += 3) {
                    if (mesh[i].windowId != kAirfieldPavement) continue;
                    for (std::size_t j = i; j < i + 3; ++j) {
                        const auto p = mesh[j].pos;
                        inside &= std::min(p.x, p.z) >= -.001 && std::max(p.x, p.z) <= grid::kCellSize + .001;
                    }
                    const auto p = mesh[i].pos;
                    area += .5 * glm::cross(mesh[i + 1].pos - p, mesh[i + 2].pos - p).y;
                    count += 3;
                }
                CHECK(inside);
                CHECK(pack::indexedCell(mesh).surfaceIndices == count);
                if (lod == 0) reference = area;
                else CHECK(std::abs(area - reference) < .05);
            }
            total += reference;
        }
        double expected=a.width*a.length+2.*a.apronHalf()*a.apronDepth();
        if (!military) {
            const auto lane=a.serviceLane();
            CHECK(lane.v0==a.apronTo());
            CHECK(lane.area()==320.);
            expected+=lane.area();
        }
        if (a.widebodyAirport()) {
            expected+=(2.*town::hub::halfLength-a.width)*2.*town::hub::halfWidth+town::hub::apron.area();
            for (const auto lane:town::hub::taxi) expected+=lane.area();
        }
        CHECK(std::abs(total-expected)<.1);
    }
}

TEST_CASE("ground: the plaza is level and joins the terrain smoothly") {
    const terrain::Island island(42);
    const double y = island.plazaHeight();
    CHECK(y > 0.0);
    for (double a = 0.0; a < 6.28; a += 0.5) {
        const glm::dvec2 d(std::cos(a), std::sin(a));
        CHECK(island.ground(d * 30.0) == y);
        CHECK(island.ground(d * terrain::kPadRadius) == y);
        for (double r = terrain::kPadRadius; r < 150.0; r += 1.0)                     
            CHECK(std::abs(island.ground(d * (r + 0.5)) - island.ground(d * r)) < 0.1);
        CHECK(island.ground(d * 200.0) == island.height(d * 200.0));
    }
}

TEST_CASE("terrain mesh: a dune keeps the beach contour at all cell distances") {
    const terrain::Island land(42);
    const auto beach=land.beachDir()*terrain::kBeachInland;
    const auto cell=grid::cellAt(beach.x,beach.y);
    for (int lod=0;lod<3;++lod) CHECK(cellTerrainQuads(land,cell,lod)>=grid::kCellTiles);
}

TEST_CASE("terrain mesh: finite, inside its cell, neighbours share their edge heights") {
    const terrain::Island island(42);
    const float size = float(grid::kCellSize);
    for (int lod = 0; lod < kLodCount; ++lod) {
        CAPTURE(lod);
        for (const grid::CellCoord c : {grid::CellCoord{0, 0}, grid::CellCoord{-3, 2},
                                        grid::CellCoord{2, -1}}) {
            CAPTURE(c.x);
            CAPTURE(c.z);
            std::vector<Vertex> a, b;
            addTerrain(a, island, c, lod);
            addTerrain(b, island, {c.x + 1, c.z}, lod);
            const int n = terrainQuads(lod);
            CHECK(a.size() >= std::size_t(n * n * 6 + 4 * 32 * 6));
            for (const Vertex& v : a) {
                CHECK(std::isfinite(v.pos.y));
                CHECK(v.pos.x >= 0.0f);
                CHECK(v.pos.x <= size);
                CHECK(v.normal.y > 0.0f);
                CHECK(v.material == std::uint32_t(Material::Ground));
            }
            const auto east = edgeHeights(a, size), west = edgeHeights(b, 0.0f);
            CHECK(east.size() == 33);
            CHECK(east == west);
            std::vector<Vertex> mixed;
            addTerrain(mixed, island, {c.x + 1, c.z}, (lod + 1) % kLodCount);
            CHECK(east == edgeHeights(mixed, 0.0f));
        }
    }
    std::vector<Vertex> v;
    addTerrain(v, island, {1, 1}, 0);
    for (std::size_t i = 0; i < std::size_t(32 * 32 * 6); i += 3)
        CHECK(glm::cross(v[i + 1].pos - v[i].pos, v[i + 2].pos - v[i].pos).y > 0.0f);
}

TEST_CASE("terrain mesh: the deep sea is empty, coarser LODs are smaller") {
    const town::Plan& plan = featurePlan42();
    const terrain::Island& island = plan.island();
    for (int lod = 0; lod < kLodCount; ++lod) {
        CHECK(generateCell(plan, {grid::kMinCell, grid::kMinCell}, lod).empty());
        CHECK(generateCell(plan, {grid::kMaxCell, 0}, lod).empty());
    }
    std::vector<Vertex> l0, l2;
    addTerrain(l0, island, {0, 0}, 0);
    addTerrain(l2, island, {0, 0}, 2);
    CHECK(l2.size() * 4 < l0.size());
}

TEST_CASE("buildings stand on level pads on dry, gentle ground") {
    for (const std::uint64_t seed : {42ull, 7ull}) {
        const town::Plan& plan = planOf(seed);
        const terrain::Island& island = plan.island();
        CAPTURE(seed);
        int placed = 0;
        for (int z = -6; z <= 6; z += 2)
            for (int x = -6; x <= 6; x += 2) {
                const grid::CellCoord c{x, z};
                const glm::dvec2 o = grid::cellOrigin(c);
                for (const Placement& p : planCell(plan, c)) {
                    ++placed;
                    CHECK(p.base - p.footing <= kMaxPadDrop + 0.7f);
                    const glm::vec2 r(p.forward.y, -p.forward.x);
                    for (const glm::vec2 q : {glm::vec2(0, 0), glm::vec2(1, 0), glm::vec2(1, 1),
                                              glm::vec2(0, 1), glm::vec2(0.5f)}) {
                        const glm::vec2 l = glm::mix(p.footprint.min, p.footprint.max, q);
                        const glm::vec2 xz = p.centre + r * l.x + p.forward * l.y;
                        const double g = island.ground(o + glm::dvec2(xz));
                        CHECK(g >= kMinPadGround - 0.5);                              
                        CHECK(g <= p.base);
                        CHECK(g >= p.footing);
                    }
                }
            }
        CHECK(placed > 40);                                                  
        const glm::dvec2 sea = island.beachDir() * (terrain::kBeachInland + 300.0);
        CHECK(planCell(plan, grid::cellAt(sea.x, sea.y)).empty());
    }
}

TEST_CASE("forest floor follows the local stands and carries fine slope across cell seams" * doctest::test_suite("full")) {
    const auto& plan = featurePlan42();
    int matched[2]{}, sampled[2]{};
    for (bool upland : {false,true}) {
        const auto centre = upland ? plan.island().mainCentre() : grid::kTownCentre;
        for (int j=-28; j<=28 && sampled[upland]<8; ++j) for (int i=-28; i<=28 && sampled[upland]<8; ++i) {
            const auto c = grid::cellAt(centre.x+i*(upland ? 1100. : 260.), centre.y+j*(upland ? 1100. : 260.));
            const auto p = grid::cellOrigin(c) + glm::dvec2(0,128);
            const auto h = plan.island().ground(p);
            if (upland ? (h<180. || h>500.) : (h<4. || h>65.)) continue;
            const auto density = canopyCoverage(plan,p);
            if (density < .56f || plan.metro().district(p) != town::District::Rural || plan.region(p).hood >= 0) continue;
            const auto sample = [&](grid::CellCoord cell, float x) {
                std::vector<Vertex> ground{{{x,float(h),128},{0,1,0},{.137f,0},glm::vec3(1),std::uint32_t(Material::Ground)}};
                tintGroundCover(ground,plan,cell);
                return ground.front().uv;
            };
            const auto uv = sample(c,0);
            CHECK(uv == sample({c.x-1,c.z},float(grid::kCellSize)));
            CHECK(std::fmod(uv.x,2.f) == doctest::Approx(.137f).epsilon(.0001));
            CHECK(-uv.y == doctest::Approx(density));
            const bool conifer = uv.x > 1.f;
            CHECK(std::abs(std::floor(uv.x*.5f)/32.f - (conifer ? density : 0.f)) < .016f);
            if (conifer != upland) continue;
            std::vector<Plant> trees;
            addForest(trees,plan,c,1);
            int total = 0, same = 0;
            for (const auto& t : trees) {
                if (!hasImpostor(t.model) || glm::length(glm::vec2(t.pos.x,t.pos.z-128.f))>20.f) continue;
                ++total;
                same += pine(t.model)==conifer;
            }
            if (total < 3) continue;
            MESSAGE("floor at ",p.x,",",h,",",p.y," pine=",conifer," canopy=",density," match=",same,"/",total);
            ++sampled[upland];
            matched[upland] += 2*same > total;
        }
        CHECK(sampled[upland] >= 5);
        CHECK(matched[upland]*3 >= sampled[upland]*2);
    }
}
