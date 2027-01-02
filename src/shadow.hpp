                                                                                              
                                                                                              
                                                                             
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
    // Flooring the centre can move either edge inward by a full texel.
    if (mapSize > 2) radius *= float(mapSize) / float(mapSize - 2);
    radius = std::ceil(radius * 16.0f) / 16.0f;

    const float texel = 2.0f * radius / float(mapSize);
    const glm::mat4 view = lightView(sunDir);
    glm::vec3 lc = glm::vec3(view * glm::vec4(centre, 1.0f));
    if (mapSize > 2) {
        lc.x = std::floor(lc.x / texel) * texel;
        lc.y = std::floor(lc.y / texel) * texel;
    }
                                                             
    const glm::mat4 proj = glm::ortho(lc.x - radius, lc.x + radius, lc.y - radius, lc.y + radius,
                                      -(lc.z + radius + kCasterReach), -(lc.z - radius));
    return {proj * view, texel, radius};
}

constexpr std::array<double,kCascades> kRefreshSeconds{1./30.,.125};

// Streaming and scene clocks can diverge during a pause. Allow one near
// interval of skew, then refresh even if scene time is still frozen.
constexpr double terrainMaxAge(int level) { return kRefreshSeconds[level]+kRefreshSeconds[0]; }

// Packed terrain deltas reach 64 m. The receiver only moves by the change
// in smoothstep since the map was drawn, whose slope is at most 1.5.
constexpr float terrainMargin(int level,double duration) {
    return float(64.*std::min(1.,1.5*terrainMaxAge(level)/duration));
}

struct Sample {
    glm::dvec3 origin{};
    glm::vec3 eye{}, forward{};
    glm::vec2 lens{};
    double time = -1.0;
    double terrainTime = 0., terrainExpiry = std::numeric_limits<double>::infinity();

    glm::vec3 source=kSunDir;

    void trackTerrain(double expiry) { terrainExpiry=std::min(terrainExpiry,expiry); }

    bool stale(int level, const Sample& next) const {
        if (glm::dot(source,next.source)<.999998f || next.terrainTime >= terrainExpiry || next.terrainTime < terrainTime ||
            next.terrainTime-terrainTime >= terrainMaxAge(level) ||
            time < 0 || next.time < time || next.time - time >= kRefreshSeconds[level] ||
            origin != next.origin || lens != next.lens) return true;
        if (eye == next.eye && forward == next.forward) return false;
        const float n = kSplits[level] * (level ? .85f : 1.f), f = kSplits[level+1];
        const auto old = sliceCorners(eye, forward, lens.y, lens.x, n, f);
        const auto fresh = sliceCorners(next.eye, next.forward, lens.y, lens.x, n, f);
        for (std::size_t i=0; i<old.size(); ++i)
            if (glm::distance(old[i], fresh[i]) > f * .015f) return true;
        return false;
    }
};

// When both timers will likely expire next frame, spend an idle frame on
// the cheaper near cascade. Never postpone a refresh or change the far timer.
inline unsigned stagger(unsigned due,const std::array<Sample,kCascades>& maps,double now,double previous) {
    const double frame=now-previous;
    if (due || frame<=0. || frame>=kRefreshSeconds[0]) return due;
    for (int i=0;i<kCascades;++i)
        if (now+frame-maps[i].time<kRefreshSeconds[i]) return 0;
    return 1u;
}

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
