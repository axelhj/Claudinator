#pragma once

#include <glm/glm.hpp>

enum class MilitaryKind { Tank, Transport, Artillery, AntiAir, Quad, Wing, Earthwork };

// Ground origin at the wheel/track contact plane. Flying models use the fuselage centre.
// Angles in radians from +Z towards +X. The turret traverses relative to the chassis.
struct MilitaryDraw {
    MilitaryKind kind;
    glm::dvec3 at;
    float yaw;
    int side = 1;
    float aim = 0;
    float firing = 0; // 1 at discharge, returning to 0 as the barrel recovers.
    float phase = 0;  // Seconds.
    glm::vec3 up{0, 1, 0};
    unsigned key=0;
    bool wreck=false;
};
