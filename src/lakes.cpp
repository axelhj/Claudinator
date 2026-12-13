#include "lakes.hpp"

#include "drainage.hpp"
#include "terrain.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace town {
namespace {

std::optional<Lake> refineLake(const terrain::Island& land, glm::dvec2 centre) {
    constexpr int n = Lake::kSide, middle = n / 2;
    constexpr double pitch = Lake::kPitch;
    Lake lake;
    lake.origin = glm::floor(centre / pitch) * pitch - double(middle) * pitch;
    const auto at = [&](std::size_t i) { return lake.origin + glm::dvec2(i % n, i / n) * pitch; };
    std::vector<float> heights(std::size_t(n) * n);
    for (std::size_t i = 0; i < heights.size(); ++i) heights[i] = float(land.height(at(i)));
    const auto flow = drainHeightfield({n, n}, heights);
    // The coarse low point can be displaced from the true bottom. Search a
    // neighbourhood inside its coarse sample instead of snapping to one point.
    std::size_t start = std::size_t(middle * n + middle);
    const auto depth = [&](std::size_t i) { return flow.spill[i] - heights[i]; };
    for (int z = middle - 5; z <= middle + 5; ++z)
        for (int x = middle - 5; x <= middle + 5; ++x) {
            const auto i = std::size_t(z * n + x);
            if (depth(i) > depth(start)) start = i;
        }
    if (depth(start) < 5.0f) return std::nullopt;
    lake.surface = flow.spill[start] - 0.8f;
    std::vector<bool> wet(heights.size());
    std::vector<std::size_t> connected{start};
    wet[start] = true;
    lake.lo = lake.hi = at(start);
    for (std::size_t k = 0; k < connected.size(); ++k) {
        const auto i = connected[k];
        const auto p = at(i);
        if (i % n < 2 || i / n < 2 || i % n >= n - 2 || i / n >= n - 2 || land.nearRiver(p, 32.0))
            return std::nullopt;
        lake.lo = glm::min(lake.lo, p);
        lake.hi = glm::max(lake.hi, p);
        for (const int offset : {-n, -1, 1, n}) {
            const auto j = std::size_t(std::ptrdiff_t(i) + offset);
            if (wet[j] || heights[j] >= lake.surface) continue;
            wet[j] = true;
            connected.push_back(j);
        }
    }
    if (connected.size() < 28) return std::nullopt;
    lake.lo -= pitch;
    lake.hi += pitch;
    lake.depths.resize(heights.size());
    for (std::size_t i = 0; i < heights.size(); ++i) {
        const float h = lake.surface - heights[i];
        lake.depths[i] = wet[i] ? h : std::min(h, -0.5f);
    }
    auto inside = start;
    auto outside = flow.downstream[inside];
    while (outside != Drainage::kOutlet && wet[outside]) {
        inside = outside;
        outside = flow.downstream[inside];
    }
    if (outside != Drainage::kOutlet) {
        const double a = heights[inside], b = heights[outside];
        const double t = b > a ? std::clamp((lake.surface - a) / (b - a), 0.0, 1.0) : 1.0;
        lake.outflow.push_back(glm::mix(at(inside), at(outside), t));
        for (auto i = outside; i != Drainage::kOutlet && lake.outflow.size() < 24; i = flow.downstream[i])
            if (glm::distance(lake.outflow.back(), at(i)) > 1.0) lake.outflow.push_back(at(i));
    }
    return lake;
}

}  // namespace

std::optional<Lake> buildLake(const terrain::Island& land) {
    constexpr int n = 224;
    const double pitch = land.mainlandRadius() * 2.0 / n;
    const auto at = [&](std::size_t i) {
        return land.mainCentre() + (glm::dvec2(i % n, i / n) - (n - 1) * 0.5) * pitch;
    };
    std::vector<float> heights(std::size_t(n) * n);
    for (std::size_t i = 0; i < heights.size(); ++i) heights[i] = float(land.height(at(i)));
    const auto flow = drainHeightfield({n, n}, heights);
    std::vector<std::pair<float, std::size_t>> candidates;
    for (std::size_t i = 0; i < heights.size(); ++i) {
        const float depth = flow.spill[i] - heights[i];
        if (depth < 4.0f || heights[i] < 65.0f || land.nearRiver(at(i), 32.0)) continue;
        const float altitude = std::clamp(heights[i], 90.0f, 420.0f);
        candidates.emplace_back(depth - 0.085f * std::abs(altitude - 210.0f), i);
    }
    std::sort(candidates.rbegin(), candidates.rend());
    std::vector<glm::dvec2> checked;
    for (const auto& candidate : candidates) {
        const auto p = at(candidate.second);
        if (std::any_of(checked.begin(), checked.end(), [&](glm::dvec2 q) { return glm::distance(p, q) < 900.0; }))
            continue;
        if (auto lake = refineLake(land, p)) return lake;
        checked.push_back(p);
        if (checked.size() == 34) break;
    }
    return std::nullopt;
}

}  // namespace town
