#include "gen/cell.hpp"
#include "gen/interior.hpp"
#include "gen/square.hpp"
#include "mesh.hpp"
#include "gen/hillside.hpp"
#include "gen/colliders.hpp"
#include "gen/vegetation.hpp"
#include "shared_plan.hpp"
#include "road_mesh_samples.hpp"

#include <doctest.h>
#include <algorithm>
#include <cmath>

using namespace gen;

TEST_CASE("a hillside front stair joins the threshold to the ground within the plot") {
    terrain::Island land(42);
    land.setGroundProfile([](std::uint64_t, glm::dvec2 p) { return 45.0 - .06 * p.y; });
    Placement p;
    p.type = BuildingType::Villa;
    p.lot = {{-12, -15}, {12, 15}};
    p.seed = 42;
    p.base = 46.4f;
    REQUIRE(fitEntrance(land, {0, 0}, p, 16.f));
    REQUIRE(p.entry.count >= 2);
    const auto last = p.entry.step(p.entry.count - 1);
    CHECK(last.max.z <= 16.25f);
    CHECK(p.entry.rise <= .31f);
    CHECK(last.max.y + p.base - land.ground({last.max.x, last.max.z}) == doctest::Approx(p.entry.rise).epsilon(.0001));
}

TEST_CASE("benches: on wide sidewalks and in parks downtown, off the carriageways, each with a collider" * doctest::test_suite("full")) {
    const town::Plan& plan = planOf(42);
    float seatHeight = 0.f;
    for (int lod : {0,1}) {
        std::vector<Vertex> vertices;
        MeshBuilder m(vertices);
        bench(m, glm::vec3(0), {0,1}, lod);
        float top = 0.f;
        for (const auto& v : vertices)
            if (v.normal.y > .99f && v.pos.z > .05f && std::abs(v.pos.x) > .9f)
                top = std::max(top,v.pos.y);
        CHECK(top == doctest::Approx(.47f));
        seatHeight = top;
    }
    int benches = 0, paved = 0;
    road_mesh_test::RoadMeshes meshes;
    for (int cz = -2; cz <= 1; ++cz)
        for (int cx = -2; cx <= 1; ++cx) {
            const grid::CellCoord cell{cx, cz};
            const glm::dvec2 o = grid::cellOrigin(cell);
            const gen::Instances in = gen::plantCell(plan, cell, 0);
            int here = 0;
            for (const gen::InstanceGroup& g : in.groups) {
                if (g.model != gen::Model::Bench) continue;
                for (std::uint32_t i = g.first; i < g.first + g.count; ++i, ++here) {
                    const glm::dvec2 p(in.data[i].pos.x + o.x, in.data[i].pos.z + o.y);
                    const bool sidewalk = meshes.covered(p, Material::Paving);
                    const double base = sidewalk ? meshes.top : plan.island().ground(p);
                    const double seat = in.data[i].pos.y + seatHeight;
                    CHECK(std::abs(seat-base-.47) < .035);
                    paved += sidewalk;
                    for (const town::Road& r : plan.roads().roads)
                        for (std::size_t k = 1; k < r.pts.size(); ++k)
                            CHECK(town::segmentDistance(p, r.pts[k - 1], r.pts[k]) > r.width * 0.5);
                }
            }
            benches += here;
            if (here == 0) continue;
            const gen::CellColliders c = gen::cellColliders(plan, cell);
            int boxes = 0;
            for (const gen::ColliderBox& b : c.boxes) boxes += b.half == glm::vec3(0.95f, 0.45f, 0.3f);
            CHECK(boxes == here);
        }
    MESSAGE(paved, " sidewalk benches of ", benches);
    CHECK(benches > 100);
    CHECK(paved > 50);
}

TEST_CASE("narrow megacity plots never produce unbounded foundations" * doctest::test_suite("full")) {
    const town::Plan& plan = planOf(town::catalogue(43).front());
    grid::CellCoord cell{};
    std::vector<Placement> placements;
    bool narrow = false;
    for (const auto& metro : plan.metro().metros()) {
        const auto centre = grid::cellAt(metro.centre.x, metro.centre.y);
        for (int z = -4; z <= 4 && !narrow; ++z)
            for (int x = -4; x <= 4 && !narrow; ++x) {
                cell = {centre.x + x, centre.z + z};
                placements = planCell(plan, cell);
                narrow = std::any_of(placements.begin(), placements.end(), [](const Placement& p) {
                    const auto size = p.footprint.size();
                    return std::min(size.x, size.y) < float(grid::kTileSize);
                });
            }
        if (narrow) break;
    }
    CAPTURE(cell.x);
    CAPTURE(cell.z);
    REQUIRE(narrow);
    REQUIRE_FALSE(placements.empty());
    for (const Placement& p : placements) {
        CHECK(p.base > -10000.0f);
        CHECK(p.footing < p.base);
        CHECK(p.base - p.footing <= kMaxPadDrop + 0.6f);
    }
    const auto mesh = generateCell(plan, cell, 2);
    CHECK(std::none_of(mesh.begin(), mesh.end(), [](const Vertex& v) {
        return !(std::abs(v.pos.y) < 10000.0f);
    }));
}

TEST_CASE("hedge crowns follow the slope and keep a consistent collision run at distance") {
    FenceSpec hedge;
    hedge.style = FenceStyle::Hedge;
    hedge.seed = 89;
    const auto ground = [](glm::vec2 p) { return p.x*.15f; };
    std::vector<Vertex> near, far;
    MeshBuilder a(near), b(far);
    std::vector<FencePanel> panels, distant;
    fenceRun(a,{{0,0},{9,0}},hedge,ground,0,&panels);
    fenceRun(b,{{0,0},{9,0}},hedge,ground,1,&distant);
    REQUIRE_FALSE(panels.empty());
    REQUIRE(panels.size() == distant.size());
    CHECK(near.size() > far.size());
    CHECK(std::any_of(near.begin(),near.end(),[](auto& v) { return isCutout(v); }));
    for (std::size_t i = 0; i < panels.size(); ++i) {
        CHECK(panels[i].solid);
        CHECK(panels[i].height == distant[i].height);
    }
}

TEST_CASE("large sites accommodate estates, industrial halls and landmark towers" * doctest::test_suite("full")) {
    const auto& plan = plan42();
    int homes=0, manors=0, warehouses=0, offices=0, towers=0;
    for (const auto& plot : plan.plots()) {
        if (plot.size.x < 34. || plot.size.y < 34.) continue;
        for (const auto& b : planCell(plan,grid::cellAt(plot.centre.x,plot.centre.y))) {
            if (b.plot != int(&plot - plan.plots().data()) || b.fuel) continue;
            const auto size = b.footprint.size();
            const float area = size.x * size.y;
            homes += b.type==BuildingType::Villa && area>=300 && area<1900;
            if (b.type==BuildingType::Villa && area>=1900) {
                ++manors;
                CHECK(b.walk.width>0);
                CHECK(b.drive.width>0);
                const auto cell=grid::cellAt(plot.centre.x,plot.centre.y);
                const auto home=interiorPlan(b,grid::cellOrigin(cell));
                REQUIRE(home);
                REQUIRE(home->stairs);
                REQUIRE(home->floors.size()==2);
                CHECK(interiorLayout(*home,0).rooms.size()>=12);
                CHECK(interiorLayout(*home,1).rooms.size()>=16);
                CHECK_FALSE(interiorStairs(*home,0).empty());
            }
            warehouses += b.type==BuildingType::Warehouse && area>=2300;
            offices += b.type==BuildingType::Office && area>=1500;
            towers += b.type==BuildingType::HighRise && area>=1100;
        }
    }
    MESSAGE("large footprints ", homes, " estates, ", manors, " grand estates, ", warehouses, " warehouses, ", offices, " offices, ", towers, " towers");
    CHECK(homes>0);
    CHECK(manors>0);
    CHECK(warehouses>0);
    CHECK(offices>0);
    CHECK(towers>0);
}

TEST_CASE("grand estates offer five times the footprint of the same regular estate") {
    for (int seed=0; seed<64; ++seed) {
        const auto regular=randomBuilding(BuildingType::Villa,seed,{{-21,-21},{21,21}},seed%4);
        const auto grand=randomBuilding(BuildingType::Villa,seed,{{-45,-45},{45,45}},seed%4);
        CHECK_FALSE(regular.villa.grand);
        CHECK(grand.villa.grand);
        const auto footprint=footprintOf(grand);
        const auto a=footprintOf(regular).size(), b=footprint.size();
        CHECK(b.x*b.y == doctest::Approx(5.f*a.x*a.y));
        CHECK(glm::all(glm::greaterThan(footprint.min,glm::vec2(-45.f))));
        CHECK(glm::all(glm::lessThan(footprint.max,glm::vec2(45.f))));
    }
}
