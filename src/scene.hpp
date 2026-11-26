// Vertex format and the lighting test scene (pure, no GL).
#pragma once

#include "material_id.hpp"

#include <glm/glm.hpp>

#include <cstdint>
#include <vector>

struct Vertex {
    glm::vec3 pos;
    glm::vec3 normal;
    glm::vec2 uv;           // metres along the surface (material textures repeat every 2 m)
    glm::vec3 color;        // linear tint, multiplies the material's albedo
    std::uint32_t material;  // Material id = texture array layer
    std::uint32_t windowId = 0;  // per-window variation seed in pbr.frag; 0 = not a window
};

struct Surface {
    Material material;
    glm::vec3 tint{1.0f};
};

// One quad centred at c spanning ±u, ±v. Counter-clockwise seen from n = u×v.
// uv runs from (0, 0) at c - u - v along u and v, in metres.
void addQuad(std::vector<Vertex>& out, glm::vec3 c, glm::vec3 u, glm::vec3 v, const Surface& s);
// Axis-aligned box from its centre and half extents. Side faces have uv v pointing up.
// `bottom` = false skips the -Y face (boxes standing on the ground never show it).
void addBox(std::vector<Vertex>& out, glm::vec3 c, glm::vec3 h, const Surface& s,
            bool bottom = true);

// Material test scene around the town-centre plaza (the world generator leaves it empty):
// an 8 m brick cube (one tile), a 2 m concrete box, and a row of 2 m material panels with a
// sphere of each material in front, and the window showcase wall (gen/windows.hpp) facing +z
// at z = kWindowShowcaseZ. The ground comes from the streamed cells.
inline constexpr float kWindowShowcaseZ = -34.0f;
std::vector<Vertex> buildTestScene();
// Stand-in player figure: a 1.8 m capsule standing on the origin, a dark nose toward -z.
std::vector<Vertex> buildFigure();
