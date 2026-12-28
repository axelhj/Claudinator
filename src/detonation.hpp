#pragma once

#include <glm/glm.hpp>

#include <cstddef>

namespace blast {

struct Event {
    glm::dvec3 at;
    bool heavy;
};

// Only the short-lived smoke trails need a clock. Audio consumers can
// independently follow the stable event order, even after the smoke lifts.
struct Plume {
    std::size_t event;
    double start;
    float opacity(double now,bool heavy) const {
        const double age=(now-start)/(heavy ? 105. : 38.);
        return float(1.-glm::smoothstep(0.,1.,age));
    }
};

}
