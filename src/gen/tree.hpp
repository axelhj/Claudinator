#pragma once

#include "scene.hpp"

#include <cstdint>
#include <vector>

namespace gen {
std::vector<Vertex> broadleafTree(std::uint64_t seed, bool grand = false);
std::vector<Vertex> liveOak(std::uint64_t seed);
std::vector<Vertex> palmTree(std::uint64_t seed);
std::vector<Vertex> pineTree(std::uint64_t seed, bool grand = false);
}
