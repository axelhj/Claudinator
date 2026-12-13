#pragma once

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <vector>

namespace town::rail_detail {

inline void smoothTightCurves(std::vector<glm::dvec2>& points, double step) {
    const int n = int(points.size());
    if (n < 3 || !(step > 0.0)) return;
    const int reach = std::min(n / 2, int(600.0 / step));
    std::vector<double> weight(points.size());
    std::vector<glm::dvec2> next(points.size());
    for (int pass = 0; pass < 200; ++pass) {
        std::fill(weight.begin(), weight.end(), 0.0);
        bool tight = false;
        for (int i = 0; i < n; ++i) {
            const glm::dvec2 a = points[std::size_t(i)] - points[std::size_t((i + n - 1) % n)];
            const glm::dvec2 b = points[std::size_t((i + 1) % n)] - points[std::size_t(i)];
            const double turn = std::acos(std::clamp(glm::dot(glm::normalize(a), glm::normalize(b)), -1.0, 1.0));
            if (turn * 300.0 <= std::min(glm::length(a), glm::length(b))) continue;
            tight = true;
            for (int k = -reach; k <= reach; ++k) {
                const auto j = std::size_t((i + k + n) % n);
                weight[j] = std::max(weight[j], std::clamp((600.0 - std::abs(k) * step) / 200.0, 0.0, 1.0));
            }
        }
        if (!tight) break;
        const int half = std::min(20, (n - 1) / 2);
        glm::dvec2 sum(0.0);
        for (int k = -half; k <= half; ++k) sum += points[std::size_t((k + n) % n)];
        for (int i = 0; i < n; ++i) {
            next[std::size_t(i)] = glm::mix(points[std::size_t(i)], sum / double(2 * half + 1), weight[std::size_t(i)]);
            sum += points[std::size_t((i + half + 1) % n)] - points[std::size_t((i - half + n) % n)];
        }
        points.swap(next);
    }
}

}
