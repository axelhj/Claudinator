// The news station (pure): a small two-storey building with a helipad on its flat roof, on a
// fixed plot of the home town (an office or downtown plot 250-600 m from the plaza, roomy and
// flat; the building on it is this one). Its front door, on the street side, and the stair hut
// on the roof are the two ends of a lift: E at one takes the player to the other (Play). The
// news helicopter stands on the pad (planes.hpp). Drawn by gen/news.
#pragma once

#include "plots.hpp"
#include "terrain.hpp"

#include <glm/glm.hpp>

#include <optional>
#include <vector>

namespace town {

struct Station {
    static constexpr double kHeight = 8.4;  // two floors, to the roof's top
    int plot = -1;
    glm::dvec2 centre{0.0}, front{0.0, 1.0};  // front: unit, to the street
    double halfW = 8.0, halfD = 8.0;          // half the building along and across the street
    double base = 0.0;                        // the ground floor's absolute y
    glm::dvec2 right() const { return {front.y, -front.x}; }
    glm::dvec2 at(double x, double y) const { return centre + right() * x + front * y; }  // y to the front
    double roof() const { return base + kHeight; }
    glm::dvec2 pad() const { return at(0.0, -0.5); }                    // the helipad's centre
    glm::dvec2 hut() const { return at(halfW - 2.0, -halfD + 2.0); }    // the stair hut's centre
    glm::vec3 door() const {  // where the player stands outside the front door
        const glm::dvec2 p = at(0.0, halfD + 1.0);
        return {float(p.x), float(base), float(p.y)};
    }
    glm::vec3 exit() const {  // where the player stands by the stair hut's door
        const glm::dvec2 p = at(halfW - 2.0, -halfD + 4.6);
        return {float(p.x), float(roof()), float(p.y)};
    }
};

std::optional<Station> placeStation(const terrain::Island& island, const std::vector<Plot>& plots);

}  // namespace town
