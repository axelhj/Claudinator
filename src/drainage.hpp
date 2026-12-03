// Regional priority flood. Samples where water may leave the grid start at its border.
#pragma once

#include <glm/glm.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <functional>
#include <limits>
#include <queue>
#include <span>
#include <utility>
#include <vector>

namespace town {

struct Drainage {
    static constexpr std::size_t kOutlet = std::numeric_limits<std::size_t>::max();
    glm::ivec2 size{};
    std::vector<float> spill;             // the lowest level at which a sample can drain
    std::vector<std::size_t> downstream;  // next sample on the drainage route
    std::vector<std::size_t> catchment;   // upstream sample count, including this sample
};

inline Drainage drainHeightfield(glm::ivec2 size, std::span<const float> height) {
    if (size.x <= 0 || size.y <= 0 || std::size_t(size.x) * std::size_t(size.y) != height.size() ||
        !std::all_of(height.begin(), height.end(), [](float h) { return std::isfinite(h); })) return {};

    Drainage out{size, std::vector<float>(height.size(), std::numeric_limits<float>::infinity()),
                 std::vector<std::size_t>(height.size(), Drainage::kOutlet),
                 std::vector<std::size_t>(height.size(), 1)};
    using Node = std::pair<float, std::size_t>;
    std::priority_queue<Node, std::vector<Node>, std::greater<Node>> open;
    const std::size_t width = std::size_t(size.x);
    const auto index = [&](glm::ivec2 p) { return std::size_t(p.y) * width + std::size_t(p.x); };
    for (int z = 0; z < size.y; ++z)
        for (int x = 0; x < size.x; ++x) {
            if (x != 0 && z != 0 && x != size.x - 1 && z != size.y - 1) continue;
            const auto i = index({x, z});
            out.spill[i] = height[i];
            open.emplace(height[i], i);
        }

    constexpr std::array<glm::ivec2, 8> kNeighbours{{
        {0, -1}, {-1, 0}, {1, 0}, {0, 1}, {-1, -1}, {1, -1}, {-1, 1}, {1, 1}}};
    std::vector<std::size_t> order;
    order.reserve(height.size());
    while (!open.empty()) {
        const auto [spill, i] = open.top();
        open.pop();
        order.push_back(i);
        const glm::ivec2 p(int(i % width), int(i / width));
        for (const auto offset : kNeighbours) {
            const auto q = p + offset;
            if (q.x < 0 || q.y < 0 || q.x >= size.x || q.y >= size.y) continue;
            const auto j = index(q);
            if (std::isfinite(out.spill[j])) continue;
            out.spill[j] = std::max(spill, height[j]);
            out.downstream[j] = i;
            open.emplace(out.spill[j], j);
        }
    }

    // On slopes, pick the steepest drop to a lower filled sample. Across a flat
    // retain the flood parent, which was popped first and leads to the spillway.
    for (const auto i : order) {
        if (out.downstream[i] == Drainage::kOutlet) continue;
        const glm::ivec2 p(int(i % width), int(i / width));
        float steepest = 0.0f;
        for (const auto offset : kNeighbours) {
            const auto q = p + offset;
            if (q.x < 0 || q.y < 0 || q.x >= size.x || q.y >= size.y) continue;
            const auto j = index(q);
            const float distance = offset.x && offset.y ? 1.41421356f : 1.0f;
            const float grade = (out.spill[i] - out.spill[j]) / distance;
            if (grade > steepest) steepest = grade, out.downstream[i] = j;
        }
    }

    // All receivers occur earlier, including chains across level basins.
    for (auto i = order.rbegin(); i != order.rend(); ++i) {
        const auto downstream = out.downstream[*i];
        if (downstream != Drainage::kOutlet) out.catchment[downstream] += out.catchment[*i];
    }
    return out;
}

}  // namespace town
