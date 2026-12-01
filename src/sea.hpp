// The long swell used by water geometry and vessels. The renderer uploads these same terms.
#pragma once

#include <glm/glm.hpp>

#include <array>
#include <cmath>
#include <numbers>

namespace sea {

inline constexpr int kSwellCount = 3;

inline const std::array<glm::vec4, kSwellCount>& swellTerms() {
    static const std::array<glm::vec4, kSwellCount> terms = [] {
        constexpr std::array lengths{157.0f, 104.0f, 196.0f};
        constexpr std::array periods{12.2f, 10.1f, 13.8f};
        constexpr std::array amplitudes{0.44f, 0.15f, 0.09f};
        constexpr std::array angles{0.53f, -0.65f, 1.65f};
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

inline float height(glm::dvec2 p, float seconds) {
    float h = 0.0f;
    const auto& waves = swellTerms();
    for (int i = 0; i < kSwellCount; ++i) {
        const auto w = waves[i];
        h += w.w * std::sin(glm::dot(glm::vec2(w), glm::vec2(p)) - w.z * seconds + 0.73f * i);
    }
    return h;
}

}  // namespace sea
