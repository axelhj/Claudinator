// Region-local mesh data for a distant terrain tile.
#pragma once

#include "grid.hpp"
#include "plan.hpp"
#include "scene.hpp"

#include <array>
#include <vector>

namespace world {

inline constexpr std::array<double, 4> kFarTile{2048.0, 8192.0, 32768.0, 131072.0};  // m a side: small, big
inline constexpr std::array<double, 4> kFarRange{20000.0, 60000.0, 230000.0, 1000000.0};
inline constexpr int kFarQuads = 32;
struct FarTile {
    int level = 0, x = 0, z = 0;  // tile (x, z) covers [x, x + 1) * kFarTile[level]
    glm::dvec2 origin() const { return glm::dvec2(x, z) * kFarTile[std::size_t(level)]; }
    std::uint64_t key() const { return grid::pack(x + (level + 1) * (1 << 20), z); }  // apart from cells'
    friend bool operator==(const FarTile&, const FarTile&) = default;
};
// A far tile's terrain and coarse landmarks, standing in for what the cells would
// draw: tinted by the crop of each farm field, and where forest grows darker and raised by
// its canopy (gen::kCanopyHeight).
std::vector<Vertex> farTerrain(const town::Plan& plan, const FarTile& t);
// The far ground's tint at p: 1 on grass, crop over grass albedo, forest green; and the
// forest's density there.
glm::vec3 farTint(const town::Plan& plan, glm::dvec2 p, float& forest, double pitch = 0.0);

}  // namespace world
