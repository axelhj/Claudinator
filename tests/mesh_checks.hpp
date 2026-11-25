// Mesh validity checks shared by the mesh and generator tests.
#pragma once

#include "scene.hpp"

#include <doctest.h>
#include <glm/glm.hpp>

#include <cmath>
#include <vector>

namespace mesh_checks {

template <class F>
void forEachTriangle(const std::vector<Vertex>& v, F&& f) {
    for (std::size_t i = 0; i + 2 < v.size(); i += 3) f(v[i], v[i + 1], v[i + 2]);
}

inline glm::vec3 triCross(const Vertex& a, const Vertex& b, const Vertex& c) {
    return glm::cross(b.pos - a.pos, c.pos - a.pos);
}
inline float triArea(const Vertex& a, const Vertex& b, const Vertex& c) {
    return 0.5f * glm::length(triCross(a, b, c));
}

// Whole triangles, no degenerate ones, unit normals that agree with the winding (dot >=
// minDot: ~1 for flat faces, lower for smooth shading), finite uvs.
inline void checkValid(const std::vector<Vertex>& v, float minDot = 0.999f) {
    REQUIRE(v.size() % 3 == 0);
    REQUIRE(!v.empty());
    int bad = 0;
    forEachTriangle(v, [&](const Vertex& a, const Vertex& b, const Vertex& c) {
        const glm::vec3 x = triCross(a, b, c);
        const float len = glm::length(x);
        if (len < 1e-7f) {
            ++bad;
            return;
        }
        for (const Vertex* p : {&a, &b, &c}) {
            if (std::abs(glm::length(p->normal) - 1.0f) > 1e-3f) ++bad;
            if (glm::dot(p->normal, x / len) < minDot) ++bad;
            if (!std::isfinite(p->uv.x) || !std::isfinite(p->uv.y)) ++bad;
        }
    });
    CHECK(bad == 0);
}

// Sum of area vectors: zero for a closed surface.
inline glm::vec3 netArea(const std::vector<Vertex>& v) {
    glm::vec3 s{0.0f};
    forEachTriangle(v, [&](const Vertex& a, const Vertex& b, const Vertex& c) {
        s += 0.5f * triCross(a, b, c);
    });
    return s;
}

// Enclosed volume by the divergence theorem (positive when normals point out).
inline float volume(const std::vector<Vertex>& v) {
    double s = 0.0;
    forEachTriangle(v, [&](const Vertex& a, const Vertex& b, const Vertex& c) {
        s += double(glm::dot(a.pos, glm::cross(b.pos, c.pos))) / 6.0;
    });
    return float(s);
}

// Convex solids: every face points away from an interior point.
inline void checkOutward(const std::vector<Vertex>& v, glm::vec3 inside) {
    int bad = 0;
    forEachTriangle(v, [&](const Vertex& a, const Vertex& b, const Vertex& c) {
        if (glm::dot((a.pos + b.pos + c.pos) / 3.0f - inside, triCross(a, b, c)) <= 0.0f) ++bad;
    });
    CHECK(bad == 0);
}

}  // namespace mesh_checks
