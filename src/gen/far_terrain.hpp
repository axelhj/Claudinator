                                                     
#pragma once

#include "damage.hpp"
#include "grid.hpp"
#include "plan.hpp"
#include "scene.hpp"

#include <array>
#include <optional>
#include <unordered_map>
#include <vector>

namespace world {

inline constexpr std::array<double, 4> kFarTile{2048.0, 8192.0, 32768.0, 131072.0};                         
inline constexpr std::array<double, 4> kFarRange{10000.0, 60000.0, 230000.0, 1000000.0};
inline constexpr int kFarQuads = 32;
struct FarTile {
    int level = 0, x = 0, z = 0;                                                    
    // Coverage and damage use the same key with or without the crown layer.
    bool crowns = true;
    glm::dvec2 origin() const { return glm::dvec2(x, z) * kFarTile[std::size_t(level)]; }
    std::uint64_t key() const { return grid::pack(x + (level + 1) * (1 << 20), z); }                      
    friend bool operator==(const FarTile&, const FarTile&) = default;
};
                                                                                  
                                                                                             
using Ruins = std::unordered_map<std::uint64_t,fire::Snapshot>;
int farTerrainQuads(const terrain::Island& land, const FarTile& tile);
std::vector<Vertex> farTerrain(const town::Plan& plan, const FarTile& t, const Ruins* ruins=nullptr);
                                                                                         
std::optional<glm::vec3> farCropTint(const town::Plan& plan, glm::dvec2 p);
glm::vec3 farTint(const town::Plan& plan, glm::dvec2 p, float& forest, double pitch = 0.0);

}                    
