#pragma once

#include <glm/glm.hpp>

#include <cstddef>

namespace blast {

// Metres from a dropped fighter bomb. The expanding fire front and
// the gameplay blast share one outer radius.
struct FighterBomb {
    static constexpr float core=10.f, strip=15.f, radius=20.f, ignite=25.f;
};

struct Event {
    glm::dvec3 at;
    bool heavy;
};

// Only the short-lived smoke trails need a clock. Audio consumers can
// independently follow the stable event order, even after the smoke lifts.
struct Plume {
    std::size_t event;
    double start;
    float baseDrop=0.f;
    float opacity(double now,bool heavy) const {
        const double age=(now-start)/(heavy ? 105. : 38.);
        return float(1.-glm::smoothstep(0.,1.,age));
    }
};

}
