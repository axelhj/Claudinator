// Timetabled boats use closed water routes without running rigid-body simulation.
#pragma once

#include "vehicle_draw.hpp"

#include <vector>

namespace town { class Plan; }

namespace sea {

BoatDraw boatAt(gen::BoatKind kind, std::uint64_t seed, glm::dvec2 position, glm::dvec2 direction, float seconds);

struct BoatRoute {
    gen::BoatKind kind;
    std::uint64_t seed;
    double speed, phase;
    std::vector<glm::dvec2> path;
    std::vector<double> arc;

    glm::dvec2 at(double distance) const;
    BoatDraw pose(float seconds) const;
};

class Shipping {
public:
    explicit Shipping(const town::Plan& plan);
    const auto& routes() const { return routes_; }
    void draws(glm::dvec3 eye, float seconds, std::vector<BoatDraw>& out) const;

private:
    std::vector<BoatRoute> routes_;
};

}  // namespace sea
