#include "gen/car.hpp"
#include "gen/cell.hpp"
#include "gen/parking.hpp"
#include "gen/road_mesh.hpp"
#include "mesh_checks.hpp"
#include "shared_plan.hpp"

#include <doctest.h>

#include <cmath>

using gen::Model;

TEST_CASE("car meshes: valid, on the ground, the size of their box") {
    for (Model m : {Model::Sedan, Model::Hatchback, Model::Pickup, Model::Van, Model::Taxi}) {
        CAPTURE(int(m));
        const glm::vec3 h = gen::carHalfExtents(m);
        for (int lod = 0; lod < gen::kPlantLods; ++lod) {
            const std::vector<Vertex> v = gen::carMesh(m, lod);
            mesh_checks::checkValid(v);
            glm::vec3 lo(1e9f), hi(-1e9f);
            for (const Vertex& x : v) lo = glm::min(lo, x.pos), hi = glm::max(hi, x.pos);
            CHECK(lo.y == doctest::Approx(0.0f).epsilon(0.01));
            CHECK(hi.y == doctest::Approx(2.0f * h.y).epsilon(0.02));
            CHECK(hi.z - lo.z == doctest::Approx(2.0f * h.z).epsilon(0.05));
            CHECK(hi.x - lo.x == doctest::Approx(2.0f * h.x).epsilon(0.05));
        }
        CHECK(gen::carMesh(m, 1).size() < gen::carMesh(m, 0).size() / 2);
    }
}

TEST_CASE("parked cars: deterministic, owned by their cell, on the road or by a building") {
    const town::Plan& plan = plan42();
    int kerbside = 0, total = 0, taxis = 0;
    for (const grid::CellCoord cell : {grid::CellCoord{-1, -1}, {0, -1}, {-7, -4}, {-7, -3}, {8, 7}}) {
        CAPTURE(cell.x);
        CAPTURE(cell.z);
        const std::vector<gen::Placement> b = gen::planCell(plan, cell);
        const std::vector<gen::Plant> cars = gen::parkCars(plan, cell, b);
        const std::vector<gen::Plant> again = gen::parkCars(plan, cell, b);
        REQUIRE(cars.size() == again.size());
        const glm::dvec2 o = grid::cellOrigin(cell);
        for (std::size_t i = 0; i < cars.size(); ++i) {
            const gen::Plant& c = cars[i];
            CHECK(c.pos == again[i].pos);
            CHECK(gen::isCar(c.model));
            const glm::dvec2 w = o + glm::dvec2(c.pos.x, c.pos.z);
            const float road = float(gen::roadHeight(plan.island(), w));
            if (std::abs(c.pos.y - road) < 1e-3f) ++kerbside;
            if (c.model == Model::Taxi) {  // yellow, at a downtown kerb
                ++taxis;
                CHECK(c.tint == gen::kTaxiPaint);
                CHECK(plan.zoneAt(w) == grid::Zone::Downtown);
            }
            CHECK(c.pos.x > -20.0f);  // kerb slots are owned by the cell; yard cars by its buildings
            CHECK(c.pos.x < float(grid::kCellSize) + 20.0f);
            // Cars stay clear of each other.
            for (std::size_t j = 0; j < i; ++j)
                CHECK(glm::length(glm::vec2(c.pos.x - cars[j].pos.x, c.pos.z - cars[j].pos.z)) > 2.5f);
        }
        total += int(cars.size());
    }
    MESSAGE("parked cars: ", total, ", at the kerb: ", kerbside, ", taxis: ", taxis);
    CHECK(taxis > 0);
    CHECK(total > 20);
    CHECK(kerbside > 10);
}

