                                                                                            
#pragma once

#include <glm/glm.hpp>

#include <array>
#include <cmath>
#include <numbers>

namespace sea {

inline constexpr int kSwellCount = 4;
inline constexpr int kOceanLevels = 8, kOceanSide = 32;

// XY is the ring centre in render coordinates, ZW the inner hole offset
// in cells. A fine ring always ends on nodes of its coarser neighbour.
inline std::array<glm::vec4, kOceanLevels> oceanGrid(glm::dvec2 origin, glm::vec2 eye) {
    std::array<glm::vec4, kOceanLevels> rings{};
    glm::dvec2 inner{};
    for (int i=0; i<kOceanLevels; ++i) {
        const double step = double(1 << i);
        const auto centre = glm::floor((origin + glm::dvec2(eye))/(2.*step)+.5)*(2.*step);
        const auto shift = i ? (inner-centre)/step : glm::dvec2(0);
        rings[i] = glm::vec4(glm::vec2(centre-origin),glm::vec2(shift));
        inner = centre;
    }
    return rings;
}

inline const std::array<glm::vec4, kSwellCount>& swellTerms() {
    static const std::array<glm::vec4, kSwellCount> terms = [] {
        constexpr std::array lengths{157.0f, 104.0f, 196.0f, 8.6f};
        constexpr std::array periods{12.2f, 10.1f, 13.8f, 2.8f};
        constexpr std::array amplitudes{0.44f, 0.15f, 0.09f, 0.10f};
        constexpr std::array angles{0.53f, -0.65f, 1.65f, -1.32f};
        std::array<glm::vec4, kSwellCount> out;
        for (int i = 0; i < kSwellCount; ++i) {
            const float k = 2.0f * std::numbers::pi_v<float> / lengths[i];
            out[i] = {k * std::cos(angles[i]), k * std::sin(angles[i]),
                      2.0f * std::numbers::pi_v<float> / periods[i], amplitudes[i]};
        }
        return out;
    }();
    return terms;
}

inline double wavePhase(glm::vec4 wave, glm::dvec2 at, float seconds, int index) {
    return glm::dot(glm::dvec2(wave), at) - double(wave.z) * seconds + .73 * index;
}

inline float height(glm::dvec2 p, float seconds) {
    float h = 0.0f;
    const auto& waves = swellTerms();
    for (int i = 0; i < kSwellCount; ++i) {
        const auto w = waves[i];
        h += w.w * float(std::sin(wavePhase(w, p, seconds, i)));
    }
    return h;
}

}                  
