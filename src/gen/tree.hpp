#pragma once

#include "gen/plants.hpp"
#include "gen/tree_look.hpp"

#include <cstdint>
#include <vector>

namespace gen {
// Additive layers share the main tree's growth sites and seasonal palette.
struct TreeLayers {
    std::vector<Vertex>* close=nullptr;
    std::vector<Vertex>* inside=nullptr;
};
std::vector<Vertex> treeMesh(Model model, TreeLook look, TreeLayers layers);
std::vector<Vertex> broadleafTree(std::uint64_t seed, bool grand = false, TreeLook look = {}, TreeLayers layers = {});
std::vector<Vertex> liveOak(std::uint64_t seed, TreeLook look = {}, TreeLayers layers = {});
std::vector<Vertex> palmTree(std::uint64_t seed, TreeLook look = {}, TreeLayers layers = {});
std::vector<Vertex> pineTree(std::uint64_t seed, bool grand = false, TreeLook look = {}, TreeLayers layers = {});
}
