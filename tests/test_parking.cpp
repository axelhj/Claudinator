#include "gen/parking_lots.hpp"
#include "parking_sites.hpp"
#include "shared_plan.hpp"

#include <doctest.h>

TEST_CASE("surface parking reserves real plots and supplies floors, entrances and usable spaces") {
    const auto& plan = plan42();
    int surface = 0, station = 0, checked = 0, cars = 0;
    for (const auto& plot : plan.plots()) {
        surface += plot.parking == town::ParkingUse::Surface;
        station += plot.parking == town::ParkingUse::Station;
        if (plot.parking == town::ParkingUse::None || checked >= 8) continue;
        ++checked;
        const auto cell = grid::cellAt(plot.centre.x, plot.centre.y);
        gen::CellColliders physics{};
        physics.cell = cell;
        gen::parkingColliders(physics, plan);
        CHECK(physics.triangles.size() >= 6);
        REQUIRE(!physics.boxes.empty());
        const auto o = grid::cellOrigin(cell);
        const auto [low, high] = town::parkingHeights(plan.island(), plot);
        CHECK(high - low <= 1.15);
        bool hasSlab = false;
        for (const auto& box : physics.boxes)
            hasSlab |= glm::distance(o + glm::dvec2(box.centre.x, box.centre.z), plot.centre) < 0.03 &&
                       std::abs(box.centre.y + box.half.y - high - 0.055) < 0.01;
        CHECK(hasSlab);
        std::vector<gen::Plant> parked;
        gen::lotCars(parked, plan, cell);
        cars += int(parked.size());
        for (const auto& car : parked) {
            const auto p = o + glm::dvec2(car.pos.x, car.pos.z) - plot.centre;
            if (std::abs(glm::dot(p, plot.right())) > plot.size.x * 0.5 ||
                std::abs(glm::dot(p, plot.front)) > plot.size.y * 0.5) continue;
            CHECK(car.pos.y == doctest::Approx(high + 0.055).epsilon(0.001));
        }
    }
    CHECK(surface > 8);
    CHECK(station >= 1);
    CHECK(cars > 8);
}
