#pragma once

#include <glm/glm.hpp>

#include <algorithm>
#include <cstddef>
#include <optional>
#include <vector>

namespace terrain { class Island; }

namespace town {

struct Lake {
    static constexpr double kPitch = 32.0;
    static constexpr int kSide = 65;
    glm::dvec2 origin{}, lo{}, hi{};
    float surface = 0.0f;
    std::vector<float> depths;  // signed depth at each sample, in metres
    std::vector<glm::dvec2> outflow;  // from the shoreline to the first receiving lowland

    double depth(glm::dvec2 p) const {
        if (glm::any(glm::lessThan(p, lo)) || glm::any(glm::greaterThanEqual(p, hi))) return 0.0;
        const auto local = (p - origin) / kPitch;
        const glm::ivec2 cell(glm::floor(local));
        const auto f = local - glm::dvec2(cell);
        const auto i = std::size_t(cell.y * kSide + cell.x);
        const double a = depths[i], b = depths[i + 1], c = depths[i + kSide], d = depths[i + kSide + 1];
        const double h = f.x + f.y <= 1.0 ? a + f.x * (b - a) + f.y * (c - a)
                                           : d + (1.0 - f.x) * (c - d) + (1.0 - f.y) * (b - d);
        return std::max(h, 0.0);
    }
};

std::optional<Lake> buildLake(const terrain::Island& land);

}  // namespace town
