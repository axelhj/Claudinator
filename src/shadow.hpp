// Sun shadow cascades (pure, no GL). Each cascade covers a slice of the camera frustum with a
// bounding sphere, so its size does not change as the camera turns, and its centre is snapped
// to whole shadow-map texels, so shadows do not shimmer as the camera moves.
#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <cmath>

namespace shadow {

// Must match kSunDir in shaders/common.glsl (direction toward the sun).
inline const glm::vec3 kSunDir = glm::normalize(glm::vec3(0.45f, 0.8f, 0.3f));

constexpr int kCascades = 2;
constexpr int kMapSize = 2048;  // texels per side, per cascade
// View-depth bounds of the cascades: [0] near, then the far edge of each cascade.
constexpr std::array<float, kCascades + 1> kSplits = {0.1f, 40.0f, 320.0f};
// How far toward the sun the map extends beyond the sphere, to catch tall casters.
constexpr float kCasterReach = 600.0f;

struct Cascade {
    glm::mat4 viewProj;  // world -> light clip space ([-1,1]^3 inside the map)
    float texelWorld;    // world size of one shadow-map texel
    float radius;        // bounding-sphere radius of the frustum slice
};

// Light-space rotation: looks along -sunDir. Fixed for a given sun, so texel snapping in
// this space is stable.
inline glm::mat4 lightView(glm::vec3 sunDir) {
    const glm::vec3 up = std::abs(sunDir.y) > 0.99f ? glm::vec3(0, 0, 1) : glm::vec3(0, 1, 0);
    return glm::lookAt(glm::vec3(0.0f), -sunDir, up);
}

// The 8 corners of the frustum slice between view depths n and f.
inline std::array<glm::vec3, 8> sliceCorners(glm::vec3 pos, glm::vec3 forward, float fovY,
                                             float aspect, float n, float f) {
    const glm::vec3 right = glm::normalize(glm::cross(forward, glm::vec3(0, 1, 0)));
    const glm::vec3 up = glm::cross(right, forward);
    const float t = std::tan(fovY * 0.5f);
    std::array<glm::vec3, 8> c{};
    int i = 0;
    for (float d : {n, f})
        for (float sx : {-1.0f, 1.0f})
            for (float sy : {-1.0f, 1.0f})
                c[i++] = pos + forward * d + right * (sx * d * t * aspect) + up * (sy * d * t);
    return c;
}

inline Cascade fitCascade(glm::vec3 pos, glm::vec3 forward, float fovY, float aspect, float n,
                          float f, glm::vec3 sunDir = kSunDir, int mapSize = kMapSize) {
    const std::array<glm::vec3, 8> corners = sliceCorners(pos, forward, fovY, aspect, n, f);
    glm::vec3 centre(0.0f);
    for (const glm::vec3& c : corners) centre += c * 0.125f;
    float radius = 0.0f;
    for (const glm::vec3& c : corners) radius = std::max(radius, glm::length(c - centre));
    radius = std::ceil(radius * 16.0f) / 16.0f;  // absorb float noise so the size is constant

    const float texel = 2.0f * radius / float(mapSize);
    const glm::mat4 view = lightView(sunDir);
    glm::vec3 lc = glm::vec3(view * glm::vec4(centre, 1.0f));
    lc.x = std::floor(lc.x / texel) * texel;
    lc.y = std::floor(lc.y / texel) * texel;
    // View space looks down -Z: the sun side is at larger z.
    const glm::mat4 proj = glm::ortho(lc.x - radius, lc.x + radius, lc.y - radius, lc.y + radius,
                                      -(lc.z + radius + kCasterReach), -(lc.z - radius));
    return {proj * view, texel, radius};
}

inline std::array<Cascade, kCascades> fitCascades(glm::vec3 pos, glm::vec3 forward, float fovY,
                                                  float aspect) {
    std::array<Cascade, kCascades> out{};
    for (int i = 0; i < kCascades; ++i)
        out[i] = fitCascade(pos, forward, fovY, aspect, kSplits[i], kSplits[i + 1]);
    return out;
}

}  // namespace shadow
