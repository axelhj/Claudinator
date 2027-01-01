                                                                                  
#pragma once

#include "vehicle_draw.hpp"
#include "sea.hpp"

#include <optional>
#include <vector>

namespace town { class Plan; }

namespace sea {

BoatDraw boatAt(gen::BoatKind kind, std::uint64_t seed, glm::dvec2 position, glm::dvec2 direction, sea::Waves waves);

struct BoatRoute {
    gen::BoatKind kind;
    std::uint64_t seed;
    double speed, phase;
    std::vector<glm::dvec2> path;
    std::vector<double> arc;

    glm::dvec2 at(double distance) const;
    BoatDraw pose(sea::Waves waves) const;
};

struct MotorTransfer {
    BoatDraw pose;
    glm::vec3 velocity;
};

class Shipping {
public:
    explicit Shipping(const town::Plan& plan);
    const auto& routes() const { return routes_; }
    std::optional<MotorTransfer> takeMotor(glm::dvec3 from, glm::vec3 velocity, sea::Waves waves);
    void draws(glm::dvec3 eye, sea::Waves waves, std::vector<BoatDraw>& out) const;

private:
    std::vector<BoatRoute> routes_;
};

}                  
