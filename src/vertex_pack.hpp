// The GPU vertex format (pure, no GL): Vertex (52 B, what generators build) packed into 32 B.
// Positions and uv stay floats (cell-local metres; uv runs to a few hundred metres, too far for
// halves); the normal is octahedral 2 x 12 bits with the material id in the top 8 bits; the
// tint is an unsigned R11 G11 B10 float (GL_UNSIGNED_INT_10F_11F_11F_REV, ~1.5 % steps, tints
// reach 7). pbr.vert / shadow.vert decode it; the attribute setup is in instancing.cpp.
#pragma once

#include "scene.hpp"

#include <glm/glm.hpp>

#include <cstdint>
#include <vector>

struct PackedVertex {
    glm::vec3 pos;
    glm::vec2 uv;
    std::uint32_t normalMaterial;  // bits 0..11 oct x, 12..23 oct y, 24..31 material
    std::uint32_t color;           // R11F (bits 0..10), G11F (11..21), B10F (22..31)
    std::uint32_t windowId;
};
static_assert(sizeof(PackedVertex) == 32);

namespace pack {

// Unsigned small floats: 5-bit exponent, `mantissa` bits (6 for 11-bit, 5 for 10-bit),
// rounded to nearest, clamped to [0, largest finite].
std::uint32_t smallFloat(float v, int mantissa);
float unSmallFloat(std::uint32_t bits, int mantissa);
std::uint32_t octNormal(glm::vec3 n);  // 24 bits; a zero normal encodes +z
glm::vec3 unOctNormal(std::uint32_t bits);

PackedVertex vertex(const Vertex& v);
Vertex unpack(const PackedVertex& p);  // for tests
std::vector<PackedVertex> vertices(const std::vector<Vertex>& v);

// An indexed triangle list: each distinct packed vertex once (in order of first use).
struct Mesh {
    std::vector<PackedVertex> vertices;
    std::vector<std::uint32_t> indices;
    std::size_t opaqueIndices = 0;  // leading indices eligible for early depth tests
    bool empty() const { return indices.empty(); }
    std::size_t bytes() const {
        return vertices.size() * sizeof(PackedVertex) + indices.size() * sizeof(std::uint32_t);
    }
};
// Packs a triangle list and merges vertices whose packed bytes are equal.
Mesh indexed(const std::vector<Vertex>& triangles);

Mesh indexedCell(const std::vector<Vertex>& triangles);

}  // namespace pack
