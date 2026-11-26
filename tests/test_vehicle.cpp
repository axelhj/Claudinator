#include "vehicle.hpp"

#include <doctest.h>

#include <cmath>

namespace {

// Flat 400 x 400 m floor at y = 0 round the origin (cells -1..0).
void floor(phys::World& w) {
    for (int cx : {-1, 0})
        for (int cz : {-1, 0}) {
            gen::CellColliders c;
            c.cell = {cx, cz};
            c.triangles = {{0, 0, 0}, {0, 0, 256}, {256, 0, 0}, {256, 0, 0}, {0, 0, 256}, {256, 0, 256}};
            w.addStatic(c);
        }
}

void run(phys::World& w, phys::Vehicle& v, const phys::DriveInput& in, float seconds) {
    for (int i = 0; i < int(seconds / phys::World::kStep); ++i) {
        v.drive(in, phys::World::kStep);
        w.step();
        v.afterStep();
    }
}

}  // namespace

TEST_CASE("vehicle: settles on its wheels, drives, steers, brakes") {
    phys::World w;
    floor(w);
    phys::Vehicle car(w, gen::carSpec(gen::Model::Sedan), {0.0f, 0.3f, 0.0f}, 0.0f);
    run(w, car, {}, 2.0f);
    CHECK(car.position().y == doctest::Approx(0.0f).epsilon(0.1));  // standing, not sunk or high
    CHECK(std::abs(car.position().y) < 0.12f);
    const glm::mat4 b = car.body(1.0f);
    CHECK(glm::vec3(b[1]).y > 0.99f);  // upright

    // Wheels sit where the mesh has them.
    const auto wheels = car.wheels();
    const gen::CarSpec s = car.spec();
    CHECK(wheels[0][3].x == doctest::Approx(s.track).epsilon(0.05));
    CHECK(wheels[0][3].z == doctest::Approx(s.wheelbase * 0.5f).epsilon(0.05));
    CHECK(std::abs(wheels[0][3].y - s.wheelR) < 0.1f);

    run(w, car, {1.0f, 0.0f, false}, 4.0f);
    CHECK(car.forwardSpeed() > 8.0f);
    CHECK(car.position().z > 10.0f);
    CHECK(std::abs(car.position().x) < 1.0f);  // straight

    // Right is the driver's right: facing +z that is -x; the heading turns clockwise (+).
    const float before = car.heading();
    run(w, car, {0.5f, 1.0f, false}, 1.5f);
    CHECK(car.position().x < -1.0f);
    CHECK(std::remainder(car.heading() - before, 6.2831853f) > 0.3f);

    run(w, car, {-1.0f, 0.0f, false}, 4.0f);  // brakes, then reverses
    CHECK(car.forwardSpeed() < 0.5f);
    CHECK(glm::vec3(car.body(1.0f)[1]).y > 0.9f);  // still upright
}
