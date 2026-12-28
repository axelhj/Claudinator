#pragma once

#include "battle_host.hpp"

namespace battle {

struct MapUnit {
    glm::dvec2 at;
    Kind kind;
    int side;
    static constexpr double range=150000.;
    bool inRange(glm::dvec2 player,double radius=range) const {
        const auto d=at-player;
        return glm::dot(d,d)<=radius*radius;
    }
};

}
