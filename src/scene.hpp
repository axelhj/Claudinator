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
};

// Ground to 6 km, an 8 m brick cube (one tile), a 2 m concrete box, a row of 2 m material
// panels with a sphere of each material in front, and concrete fog-marker pillars to 3 km.
std::vector<Vertex> buildTestScene();
