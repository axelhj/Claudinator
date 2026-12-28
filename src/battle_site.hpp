#pragma once

#include <glm/glm.hpp>

#include <array>
#include <cstddef>
#include <optional>
#include <vector>

namespace town { class Plan; }

namespace battle {

using Point=glm::dvec2;
struct Opening {
    int seed,warmup,contact;
    Point origin;
};
struct Site {
    Opening opening{};
    Point centre{}, approach{};
    std::array<int,2> fields{};
    std::array<Point,2> aprons{};
    std::array<bool,2> staff{true,true};
    double relief=0.;
    int buildings=0;
    // The front of the dry-valley scenario. The two rear echelons
    // converge here, with their bases at the actual runway thresholds.
    Point project(Point p,const std::array<Point,2>& bases) const;
};

inline constexpr int kFronts=5;
std::vector<Site> locateAll(const town::Plan& plan);
std::optional<Site> locate(const town::Plan& plan);
// Keep the slot's two runways and team assignments. The caller supplies
// the new Battle opening after the host has located its first engagement.
Site relocate(const town::Plan& plan,const std::vector<Site>& active,std::size_t index,int seed);

}
