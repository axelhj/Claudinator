// The trophy's shape (pure): a gold cup's half profile, turned about its axis. Points go from
// the foot (y = 0) to the rim (y = 1), x the radius in the same units: a stepped plinth, a
// stem with a knob, then a bowl flaring out to the rim. Drawn by hud::cup.
#pragma once

#include <glm/glm.hpp>

#include <cmath>
#include <vector>

namespace missions {

inline std::vector<glm::vec2> cupProfile() {
    std::vector<glm::vec2> p = {
        {0.30f, 0.00f}, {0.30f, 0.06f}, {0.24f, 0.07f}, {0.24f, 0.13f},  // plinth, two steps
        {0.16f, 0.15f}, {0.06f, 0.20f}, {0.05f, 0.30f},                  // foot into the stem
        {0.10f, 0.34f}, {0.05f, 0.38f}, {0.06f, 0.44f}};                 // the knob
    // The bowl: a quarter ellipse from the stem up to the rim, then a lip.
    for (int i = 1; i <= 10; ++i) {
        const float a = 1.5708f * float(i) / 10.0f;
        p.push_back({0.06f + 0.30f * std::sin(a), 0.44f + 0.52f * (1.0f - std::cos(a))});
    }
    p.push_back({0.38f, 1.0f});
    return p;
}

}  // namespace missions
