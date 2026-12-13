#pragma once
#include "vehicle.hpp"
#include <doctest.h>
#include <cmath>

namespace steering_test {
inline void runway(phys::World &world) {
    gen::CellColliders floor;
    floor.cell = {0, 0};
    floor.triangles = {{-5000, 0, -2000}, {-5000, 0, 12000}, {5000, 0, -2000},
                       {5000, 0, -2000},  {-5000, 0, 12000}, {5000, 0, 12000}};
    world.addStatic(floor);
}
inline void step(phys::World &world, phys::Vehicle &car, const phys::DriveInput &in) {
    car.drive(in, phys::World::kStep);
    world.step();
    car.afterStep();
}
inline void accelerate(phys::World &world, phys::Vehicle &car, float speed) {
    for (int i = 0; i < 60; ++i)
        step(world, car, {});
    for (int i = 0; i < 3000 && car.forwardSpeed() < speed; ++i)
        step(world, car, {1});
    REQUIRE(car.forwardSpeed() >= speed);
    REQUIRE(car.wheelsOnGround() == 4);
}
struct Result {
    float lateral, heading, travelAngle, maximumSteer, finalSteer, wheelAngle, speed, up;
};
inline Result gesture(float speed, int pressed, float distance, float side = 1,
                      gen::Model model = gen::Model::Sedan) {
    phys::World world;
    runway(world);
    phys::Vehicle car(world, gen::carSpec(model), {0, .3f, 0}, 0);
    accelerate(world, car, speed);
    const auto origin = car.position();
    const auto frame = car.body(1);
    const glm::vec3 right = glm::normalize(glm::vec3(frame[0])), forward = glm::normalize(glm::vec3(frame[2]));
    const float h0 = car.heading();
    float maximum = 0, wheelAngle = 0;
    for (int i = 0; i < 600; ++i) {
        const float input = i < pressed ? side : 0;
        step(world, car, {.throttle = .3f, .steer = input, .keys = true});
        if (std::abs(car.steering()) > maximum) {
            maximum = std::abs(car.steering());
            const auto wheel = car.wheels()[0];
            wheelAngle = std::atan2(std::abs(wheel[0].z), std::abs(wheel[0].x));
        }
        if (glm::dot(car.position() - origin, forward) >= distance) {
            const auto v = car.velocity();
            return {glm::dot(car.position() - origin, right),
                    std::remainder(car.heading() - h0, 6.2831853f),
                    std::atan2(glm::dot(v, right), glm::dot(v, forward)),
                    maximum,
                    car.steering(),
                    wheelAngle,
                    glm::length(v),
                    car.body(1)[1].y};
        }
    }
    FAIL("did not reach the distance checkpoint");
    return {};
}
} // namespace steering_test
