#pragma once

#include "grid.hpp"
#include "noise.hpp"

#include <glm/glm.hpp>

#include <cstdint>
#include <unordered_map>
#include <unordered_set>

namespace terrain {

class ReliefMask {
public:
    void protect(glm::dvec2 lo, glm::dvec2 hi);

    // Cache the distance at shared corners once per surveyed window.
    // The interpolated shoulders cross cell borders without a step.
    void shapeShoulders(std::uint64_t seed);

    double weight(glm::dvec2 p) const;

private:
    static constexpr double kPitch = 1024.0;
    std::unordered_set<std::uint64_t> protected_;
    std::unordered_map<std::uint64_t,glm::vec4> slopes_;
    std::uint64_t seed_=0;
};

double ravine(std::uint64_t seed, glm::dvec2 local);

double ridgeHeight(std::uint64_t seed, glm::dvec2 p, glm::dvec2 a, glm::dvec2 b,
                          double width, double scale);

}                      
