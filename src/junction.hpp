#pragma once

#include "rng.hpp"

#include <glm/glm.hpp>

#include <cmath>
#include <compare>
#include <unordered_map>
#include <unordered_set>

namespace town {

// Junctions are snapped to a centimetre. A region can extend beyond
// 2^31 centimetres in either direction, so keep both signed coordinates.
struct JunctionKey {
    std::int64_t x, z;
    explicit JunctionKey(glm::dvec2 p) : x(std::llround(p.x * 100.)), z(std::llround(p.y * 100.)) {}
    auto operator<=>(const JunctionKey&) const = default;
};

struct JunctionHash {
    std::size_t operator()(JunctionKey k) const { return rng::hash(0x5A17, k.x, k.z); }
};

template<class T>
using JunctionMap = std::unordered_map<JunctionKey, T, JunctionHash>;
using JunctionSet = std::unordered_set<JunctionKey, JunctionHash>;

} // namespace town
