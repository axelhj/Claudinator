#pragma once

#include "gen/interior.hpp"

namespace gen {

// A seated resident uses a single local point at the height of a cushion.
// A standing resident walks a reversible polyline in floor coordinates.
struct Occupant {
    std::uint64_t id;
    bool officer;
    float seat;
    glm::vec2 facing;
    std::vector<glm::vec2> route;
    bool clerk=false;
    bool seated() const { return seat>0; }
    bool operator==(const Occupant&) const = default;
};

std::vector<Occupant> occupants(const InteriorPlan& plan,int level);

}
