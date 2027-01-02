#pragma once

#include <cstdint>

#include <glm/glm.hpp>

#include <vector>

namespace terrain {

inline constexpr float kAlpineGrassLimit = 1150.0f;

struct Massif {
    static constexpr double kReach = 6200.0;
    glm::dvec2 summit{}, valley{}, axis{1.0, 0.0};
    bool placed = false;
    static constexpr int kSamples = 257;
    static constexpr double kPitch = 38.;
    std::vector<float> incision{};
    void erode(std::uint64_t seed);
    double cutAt(glm::dvec2 local) const;

    bool reserves(glm::dvec2 at, double margin = 0.0) const {
        if (!placed) return false;
        const auto top = at - summit, floor = at - valley;
        const double upper = 4400.0 + margin, approach = 1400.0 + margin;
        return glm::dot(top, top) < upper * upper || glm::dot(floor, floor) < approach * approach;
    }

    double rise(std::uint64_t seed, glm::dvec2 at) const;
};

}                      
