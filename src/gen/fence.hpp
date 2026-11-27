// Fences and walls along a polyline (pure). Panels are ~2.4 m between posts; each panel stands
// level on the higher of its two ends, so a fence steps down a slope (post-and-rail and
// dry-stone walls follow the slope instead). Picket, board, chain-link, iron and rail panels
// are single cut-out quads (Material::Fence; the pattern is in shaders/fence.glsl, picked by
// fenceId), so a long fence costs a few vertices per panel. LOD0: posts, rails, barbed wire,
// missing and leaning panels; LOD1: just the cut-out strip (hedges and walls as blocks);
// LOD2: nothing.
#pragma once

#include "mesh.hpp"

#include <glm/glm.hpp>

#include <cstdint>
#include <functional>
#include <vector>

namespace gen {

enum class FenceStyle : std::uint8_t {
    Picket, Board, ChainLink, Iron, Hedge, BrickWall, PostRail, DryStone, Count
};
// Cut-out pattern ids (bits 0..3 of the windowId of Material::Fence vertices; shaders/fence.glsl).
enum class FencePattern : std::uint32_t { Solid, Picket, Board, ChainLink, Iron, Rails };
// The windowId carrying a pattern and the panel height (bits 8..19, cm).
std::uint32_t fenceId(FencePattern p, float height);

struct FenceSpec {
    FenceStyle style = FenceStyle::Picket;
    float height = 1.0f;
    glm::vec3 color{0.92f};
    float missing = 0.0f;  // chance a panel is gone (LOD0)
    float lean = 0.0f;     // chance a panel leans over (LOD0)
    bool barbed = false;   // chain-link: three strands of barbed wire on top
    std::uint64_t seed = 0;
};

// Absolute ground height at a cell-local xz.
using GroundFn = std::function<float(glm::vec2)>;

// One panel between two posts, for physics (gen/colliders): cut-out panels become loose boards
// a car knocks over, hedges and walls (solid) stay put.
struct FencePanel {
    glm::vec3 a{0.0f}, b{0.0f};  // cell-local ends of its bottom edge (y absolute)
    float height = 1.0f;
    float width = 0.06f;          // thickness (solid: the block's)
    bool solid = false;           // hedge or wall
    std::uint32_t windowId = 0;   // fenceId (cut-out panels)
    glm::vec3 color{1.0f};
};
// A cut-out panel's mesh on its own: centred on the origin, along x, `height` up y.
std::vector<Vertex> fencePanelMesh(float length, float height, std::uint32_t windowId, glm::vec3 color);

// With `panels`, also lists the panels there are at LOD 0 (missing ones left out).
void fenceRun(MeshBuilder& m, const std::vector<glm::vec2>& pts, const FenceSpec& spec,
              const GroundFn& ground, int lod, std::vector<FencePanel>* panels = nullptr);

}  // namespace gen
