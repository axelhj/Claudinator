#pragma once

#include "scene.hpp"
#include "gen/tree_look.hpp"

#include <cstdint>
#include <vector>

namespace gen {
std::vector<Vertex> broadleafTree(std::uint64_t seed, bool grand = false, TreeLook look = {}, std::vector<Vertex>* close = nullptr);
std::vector<Vertex> liveOak(std::uint64_t seed, TreeLook look = {}, std::vector<Vertex>* close = nullptr);
std::vector<Vertex> palmTree(std::uint64_t seed, TreeLook look = {}, std::vector<Vertex>* close = nullptr);
std::vector<Vertex> pineTree(std::uint64_t seed, bool grand = false, TreeLook look = {}, std::vector<Vertex>* close = nullptr);
}
