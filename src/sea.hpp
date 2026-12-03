// The long swell used by water geometry and vessels. The renderer uploads these same terms.
#pragma once

#include <glm/glm.hpp>

#include <array>
#include <cmath>
#include <numbers>

namespace sea {

inline constexpr int kSwellCount = 4;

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

}  // namespace sea
