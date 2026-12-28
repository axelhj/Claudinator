#pragma once

#include <glm/glm.hpp>

#include <array>
#include <optional>

namespace town { class Plan; }

namespace battle {

using Point=glm::dvec2;
struct Site {
    Point centre{}, approach{};
    std::array<int,2> fields{};
    std::array<Point,2> aprons{};
    double relief=0.;
    int buildings=0;
    // The front of the dry-valley scenario. The two rear echelons
    // converge here, with their bases at the actual runway thresholds.
    Point project(Point p,const std::array<Point,2>& bases) const;
};

std::optional<Site> locate(const town::Plan& plan);

}
