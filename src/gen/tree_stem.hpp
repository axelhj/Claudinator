                                                                                
#pragma once
#include "gen/plant_parts.hpp"
#include <cmath>
namespace gen::plant {
inline void detailedStem(std::vector<Vertex>& out, glm::vec3 a, glm::vec3 b,
                         float radius, float tip, const Brush& bark, int rings = 10, int sides = 20) {
    const auto direction = b - a;
    const auto axis = glm::normalize(direction);
    const auto x = glm::normalize(glm::cross(axis, std::abs(axis.y) < .9f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0)));
    const auto z = glm::cross(axis, x);
    const auto centre = [&](float t) {
        return a + t * direction + glm::vec3(std::sin(t * 5), 0, std::sin(t * 7)) *
            (radius * .18f * std::sin(t * 3.14159265f));
    };
    const auto width = [&](float t) { return glm::mix(radius, tip, t) * (1 + .65f * std::exp(-t * 15)); };
    const auto point = [&](int ring, int side) {
        const float t = float(ring) / rings, angle = float(side % sides) * 6.2831853f / sides;
        return centre(t) + width(t) * (std::cos(angle) * x + std::sin(angle) * z);
    };
    for (int ring = 0; ring < rings; ++ring)
        for (int side = 0; side < sides; ++side) {
            const int rr[] = {ring, ring, ring + 1, ring, ring + 1, ring + 1};
            const int ss[] = {side, side + 1, side + 1, side, side + 1, side};
            for (int k = 0; k < 6; ++k) {
                const float t = float(rr[k]) / rings;
                const auto at = point(rr[k], ss[k]);
                const auto normal = glm::normalize(at - centre(t) + axis * (radius - tip) * .1f);
                vertex(out, at, normal, {float(ss[k]) / sides * radius * 6.2831853f, t * glm::length(direction)}, bark);
            }
        }
    for (int i = 0; i < 7; ++i) {
        const float angle = float(i) * 6.2831853f / 7.0f;
        const glm::vec3 side(std::cos(angle), 0, std::sin(angle));
        tube(out, a + side * radius * 0.4f + glm::vec3(0, radius * 1.8f, 0),
             a + side * radius * 3.0f, radius * 0.48f, radius * 0.08f, 8, bark);
    }
}
}                         
