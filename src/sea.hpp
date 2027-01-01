                                                                                            
#pragma once

#include <glm/glm.hpp>

#include <array>
#include <cmath>
#include <numbers>

namespace sea {

inline constexpr int kSwellCount = 4;
inline constexpr int kOceanLevels = 8, kOceanSide = 32;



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

// Shared by floating bodies, swimmers and the ocean vertex shader.
inline float swellScale(glm::vec4 weather) {
    return 1.f+.42f*weather.x+.60f*weather.y+.24f*weather.w;
}

struct Waves {
    float seconds, scale;
    Waves(float time, float amplitude=1.f) : seconds(time),scale(amplitude) {}
};

inline float height(glm::dvec2 p, Waves wavesAt) {
    float h = 0.0f;
    const auto& waves = swellTerms();
    for (int i = 0; i < kSwellCount; ++i) {
        const auto w = waves[i];
        h += w.w * float(std::sin(wavePhase(w, p, wavesAt.seconds, i)));
    }
    return h*wavesAt.scale;
}

}                  
