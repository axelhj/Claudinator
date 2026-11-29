// Closed solids for vehicle models (pure): flat-shaded triangles, six-sided blocks, wing-like
// panels, rods and smooth lofted tubes along z, wheels. Shared by the aircraft and the trains.
#pragma once

#include "scene.hpp"

#include <glm/glm.hpp>

#include <array>
#include <vector>

namespace gen {

using Out = std::vector<Vertex>;

void push(Out& out, glm::vec3 p, glm::vec3 n, const Surface& s);
// A triangle facing away from `inside`, flat shaded.
void tri(Out& out, glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 inside, const Surface& s);
// A closed six-sided solid: corners 0-3 one end, 4-7 the other, in matching order.
void hexa(Out& out, const std::array<glm::vec3, 8>& c, const Surface& s);
// A wing, tail plane or fin on both sides (fin: x = 0, mirrored = false): root and tip chords
// (front, back z) at their (x, y), each `t` thick across the surface (vertical: across x).
struct Panel {
    glm::vec2 root, tip;    // (x, y) of root and tip
    glm::vec2 rootZ, tipZ;  // (front, back)
    float rootT, tipT;
    bool vertical = false;
};
void panel(Out& out, const Panel& p, const Surface& s, bool mirrored = true);
// A square rod from a to b, w thick.
void rod(Out& out, glm::vec3 a, glm::vec3 b, float w, const Surface& s);
// A smooth tube along z through elliptic sections (centre (cx, cy), radii rx, ry), capped.
struct Ring {
    float z, cy, rx, ry, cx = 0.0f;
};
void tube(Out& out, const std::vector<Ring>& rings, const Surface& s, int seg = 14);
// A wheel of radius r and half width w on the axle through c (along x).
void wheel(Out& out, glm::vec3 c, float r, float w);

}  // namespace gen
