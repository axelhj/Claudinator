                                                                                              
                                                                                              
                                                                             
#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace shadow {

                                                                        
inline const glm::vec3 kSunDir = glm::normalize(glm::vec3(0.45f, 0.8f, 0.3f));

constexpr int kCascades = 2;
constexpr int kMapSize = 2048;                                 
                                                                                  
constexpr std::array<float, kCascades + 1> kSplits = {0.1f, 40.0f, 320.0f};
                                                                                   
constexpr float kCasterReach = 600.0f;

struct Cascade {
    glm::mat4 viewProj;                                                        
    float texelWorld;                                         
    float radius;                                                      
};

                                                                                         
                        
inline glm::mat4 lightView(glm::vec3 sunDir) {
    const glm::vec3 up = std::abs(sunDir.y) > 0.99f ? glm::vec3(0, 0, 1) : glm::vec3(0, 1, 0);
    return glm::lookAt(glm::vec3(0.0f), -sunDir, up);
}

                                                                  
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
    radius = std::ceil(radius * 16.0f) / 16.0f;                                               

    const float texel = 2.0f * radius / float(mapSize);
    const glm::mat4 view = lightView(sunDir);
    glm::vec3 lc = glm::vec3(view * glm::vec4(centre, 1.0f));
    lc.x = std::floor(lc.x / texel) * texel;
    lc.y = std::floor(lc.y / texel) * texel;
                                                             
    const glm::mat4 proj = glm::ortho(lc.x - radius, lc.x + radius, lc.y - radius, lc.y + radius,
                                      -(lc.z + radius + kCasterReach), -(lc.z - radius));
    return {proj * view, texel, radius};
}

// Keep the projection and the view that produced each depth map together.
struct Sample {
    glm::dvec3 origin{};
    glm::vec3 eye{}, forward{};
    glm::vec2 lens{};
    double time = -1.0;
    // The streamer drives terrain morphs on its own clock. Each cascade
    // tracks only the fades of grids it actually drew. On expiry the fine
    // grid can disappear, taking the per-vertex correction with it.
    double terrainTime = 0., terrainExpiry = std::numeric_limits<double>::infinity();

    glm::vec3 source=kSunDir;

    void trackTerrain(double expiry) { terrainExpiry=std::min(terrainExpiry,expiry); }

    bool stale(int level, const Sample& next) const {
        if (glm::dot(source,next.source)<.999998f || next.terrainTime >= terrainExpiry || next.terrainTime < terrainTime ||
            time < 0 || next.time < time || next.time - time >= (level ? .125 : 1.0/30.0) ||
            origin != next.origin || lens != next.lens) return true;
        if (eye == next.eye && forward == next.forward) return false;
        // Bound motion of all slice corners within the shadow scissor margin,
        // including yaw at steep camera pitches.
        const float n = kSplits[level] * (level ? .85f : 1.f), f = kSplits[level+1];
        const auto old = sliceCorners(eye, forward, lens.y, lens.x, n, f);
        const auto fresh = sliceCorners(next.eye, next.forward, lens.y, lens.x, n, f);
        for (std::size_t i=0; i<old.size(); ++i)
            if (glm::distance(old[i], fresh[i]) > f * .015f) return true;
        return false;
    }
};

// Parent weight for the live grid, plus the offset needed to reconstruct
// its exact position when each cached shadow map was rasterized.
inline float terrainMorph(double now,double start,double duration,bool outgoing,
                          const std::array<Sample,kCascades>& maps, glm::vec2* delta=nullptr) {
    const auto weight=[&](double t) {
        const auto progress=float(glm::smoothstep(0.,duration,t-start));
        return outgoing ? progress : 1.f-progress;
    };
    const float current=weight(now);
    if (delta) for (int i=0;i<kCascades;++i)
        (*delta)[i]=weight(maps[i].terrainTime)-current;
    return current;
}

inline std::array<Cascade, kCascades> fitCascades(glm::vec3 pos, glm::vec3 forward, float fovY,
                                                  float aspect) {
    std::array<Cascade, kCascades> out{};
    for (int i = 0; i < kCascades; ++i)
        out[i] = fitCascade(pos, forward, fovY, aspect, kSplits[i], kSplits[i + 1]);
    return out;
}

}                     
