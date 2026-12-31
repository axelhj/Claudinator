#pragma once

#include <glm/glm.hpp>

#include <cmath>
#include <span>

namespace town {

// World positions stay in the player's simulation frame. The atlas and
// a neighbouring detailed map can have a different local origin.
struct MapPatrol {
    using Point=glm::dvec2;
    std::span<const Point> units{};
    Point origin{};

    // Keep a distant pursuer on the compass rim until contact is lost.
    static Point bearing(Point player,Point at,double radius) {
        const auto d=at-player;
        const double range=glm::length(d);
        return range>radius && range>0. ? player+d*(radius/range) : at;
    }

    // Use real time so the beacon still flashes while the map pauses play.
    static bool bright(double seconds) {
        return std::fmod(seconds,.78)<.39;
    }
};

}
