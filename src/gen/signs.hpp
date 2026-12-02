// Traffic signs of one cell (pure, thread-safe): white faces with a black border and a short
// text or a symbol (drawn in shaders/sign.glsl) on shiny metal posts by the kerb (on the
// verge where there is no sidewalk), about every kSignSpacing along a town's roads and roads
// between towns, alternating sides, and before some road ends (junctions), facing the
// traffic coming. None on highways. Owned by the cell their post stands in.
#pragma once

#include "gen/cell.hpp"
#include "mesh.hpp"

#include <cstdint>
#include <vector>

namespace gen {

inline constexpr double kSignSpacing = 140.0;  // m along a road between signs
inline constexpr float kSignPostHalfWidth = 0.03f;
inline constexpr float kSignHeight = 2.1f;     // m from the road to the face's bottom edge
inline constexpr std::uint32_t kTextSign = 2, kSymbolSign = 3;  // sign.glsl kinds

struct SignSpot {
    glm::dvec2 pos;   // the post
    glm::dvec2 face;  // unit: the way the face looks
    double base = 0.0;    // the road's height there (the post sinks below it to the ground)
    double ground = 0.0;  // the ground's
    std::uint32_t kind = kTextSign, seed = 0;
    float panelHeight() const { return kind == kTextSign ? 0.75f : 0.6f; }
    float postBottom() const;
    float postTop() const { return float(base) + kSignHeight + panelHeight(); }
};

std::vector<SignSpot> signSpots(const town::Plan& plan, grid::CellCoord cell);
// Posts and faces at LOD 0 and 1 (none at LOD 2), in the cell's local frame.
void addSigns(MeshBuilder& m, const town::Plan& plan, grid::CellCoord cell, int lod);

}  // namespace gen
