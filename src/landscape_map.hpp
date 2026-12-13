#pragma once

#include "drainage.hpp"
#include "terrain.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace town {

                                                                               
inline std::vector<std::uint8_t> watershedMap(const terrain::Island& land, int pixels) {
    constexpr int side = 384;
    const glm::dvec2 centre = land.mainCentre();
    const double half = land.mainlandRadius() * 1.28, step = 2.0 * half / side;
    const auto at = [&](std::size_t index) {
        return (glm::dvec2(double(index % side), double(index / side)) + 0.5) * step + centre - half;
    };
    std::vector<float> heights(std::size_t(side) * side);
    for (std::size_t i = 0; i < heights.size(); ++i)
        heights[i] = float(land.height(at(i)));
    const auto drainage = drainHeightfield({side, side}, heights);
    auto rgb = terrain::debugMap(land, pixels, false, half, centre);
    const auto toPixel = [&](glm::dvec2 p) { return (p - centre + half) * (pixels / (2.0 * half)); };
    const auto paint = [&](glm::ivec2 p, glm::vec3 color, float alpha) {
        if (p.x < 0 || p.y < 0 || p.x >= pixels || p.y >= pixels) return;
        const auto first = std::size_t(p.y * pixels + p.x) * 3;
        for (int c = 0; c < 3; ++c) {
            const auto j = first + std::size_t(c);
            rgb[j] = std::uint8_t(glm::mix(float(rgb[j]), color[c], alpha));
        }
    };
    std::vector<bool> visited(heights.size());
    std::vector<std::size_t> basin;
    constexpr std::array<glm::ivec2, 4> neighbours{{{1, 0}, {-1, 0}, {0, 1}, {0, -1}}};
    for (std::size_t i = 0; i < heights.size(); ++i) {
        const float level = drainage.spill[i];
        const auto eligible = [&](std::size_t j) {
            return !visited[j] && heights[j] > 4.0f && level == drainage.spill[j] && level - heights[j] > 2.0f;
        };
        if (!eligible(i)) continue;
        basin.assign(1, i);
        visited[i] = true;
        for (std::size_t n = 0; n < basin.size(); ++n) {
            const auto j = basin[n];
            const glm::ivec2 p(int(j % side), int(j / side));
            for (const auto delta : neighbours) {
                const auto q = p + delta;
                if (q.x < 0 || q.y < 0 || q.x >= side || q.y >= side) continue;
                const auto next = std::size_t(q.y * side + q.x);
                if (!eligible(next)) continue;
                basin.push_back(next);
                visited[next] = true;
            }
        }
        if (basin.size() < 7 || basin.size() > 150) continue;                                                          
        for (const auto j : basin) {
            const auto p = toPixel(at(j));
            const auto lo = glm::ivec2(glm::floor(p - 0.5 * pixels / side));
            const auto hi = glm::ivec2(glm::ceil(p + 0.5 * pixels / side));
            for (int z = lo.y; z < hi.y; ++z)
                for (int x = lo.x; x < hi.x; ++x) paint({x, z}, {20.0f, 113.0f, 167.0f}, 0.72f);
        }
    }
    for (std::size_t i = 0; i < heights.size(); ++i) {
        const auto receiver = drainage.downstream[i];
        if (receiver == Drainage::kOutlet || drainage.catchment[i] < 65 || heights[i] <= 0.0f) continue;
        const auto a = toPixel(at(i)), b = toPixel(at(receiver));
        const int steps = int(glm::ceil(glm::length(b - a)));
        const float strong = glm::smoothstep(65.0f, 600.0f, float(drainage.catchment[i]));
        for (int k = 0; k <= steps; ++k)
            paint(glm::ivec2(glm::floor(glm::mix(a, b, double(k) / steps))),
                  glm::mix(glm::vec3(48.0f, 157.0f, 184.0f), glm::vec3(14.0f, 94.0f, 166.0f), strong), 0.9f);
    }
                                                                              
    for (const auto& r : land.watershed().reaches()) {
        const auto a = toPixel(r.from.position), b = toPixel(r.to.position);
        const int steps = std::max(1, int(glm::ceil(glm::distance(a, b))));
        for (int k = 0; k <= steps; ++k)
            paint(glm::ivec2(glm::floor(glm::mix(a, b, double(k) / steps))), {76.0f, 233.0f, 247.0f}, 1.0f);
    }
    return rgb;
}

}                   
