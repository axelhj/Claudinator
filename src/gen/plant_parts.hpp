// Pieces plants are made of (pure, no GL): tapered tubes for trunks and branches, lumpy blobs
// for the leaf mass, and cut-out leaf cards round it (their pattern is drawn by
// shaders/foliage.glsl from the card's windowId; uv runs 0..1 across each card). Foliage
// normals point away from a centre instead of along the faces, so a crown shades as one soft
// volume rather than as a heap of flat quads.
#pragma once

#include "rng.hpp"
#include "scene.hpp"

#include <glm/glm.hpp>

#include <cstdint>
#include <vector>

namespace gen::plant {

// Foliage patterns (windowId bits 0..3 on Material::Leaves; 0 = opaque leaf mass).
enum Pattern : std::uint32_t {
    kSolid = 0, kBroadleaf = 1, kFrond = 2, kNeedles = 3, kBlades = 4, kMoss = 5, kSmallLeaves = 6,
    kFlowers = 7,  // blossoms: the vertex colour is their albedo (no leaf texture)
    kFan = 8,      // palmetto fan: segments spread from the middle of the card's bottom edge
};

struct Brush {
    Material material = Material::Bark;
    glm::vec3 tint{1.0f};
    std::uint32_t id = 0;  // windowId: the foliage pattern + a seed in bits 8..
};

void vertex(std::vector<Vertex>& out, glm::vec3 p, glm::vec3 n, glm::vec2 uv, const Brush& b);

// Open tapered tube from a (radius ra) to b (rb); uv = (metres round, metres along + v0).
void tube(std::vector<Vertex>& out, glm::vec3 a, glm::vec3 b, float ra, float rb, int sides,
          const Brush& brush, float v0 = 0.0f);
// Closed lumpy ellipsoid (an icosahedron split `detail` times) round c with radii r; each
// vertex pushed out by up to `lump` of its radius. Normals blend the blob's own outward
// direction with the direction from `shadeCentre` (the whole crown).
void blob(std::vector<Vertex>& out, glm::vec3 c, glm::vec3 r, int detail, float lump, Rng& rng,
          glm::vec3 shadeCentre, const Brush& b);
// `count` square cards of side `size`, centred on random points of the shell between 0.55
// and 1 of the ellipsoid (c, r), each tilted at random; normals as for blob.
void leafCards(std::vector<Vertex>& out, glm::vec3 c, glm::vec3 r, int count, float size,
               Rng& rng, glm::vec3 shadeCentre, const Brush& b);
// A random unit vector (uniform on the sphere).
glm::vec3 randomDir(Rng& rng);

// A crown is leaf clusters; each is dressed as a dark leaf mass under `cards` cut-out cards at
// LOD 0, and as a fuller, lighter mass alone at LOD 1. With no cards (trees) every LOD is the
// full, lighter mass, a smooth lumpy blob near and a 20-triangle one far: opaque, so a forest
// costs little to draw (but looks plain from inside a crown).
struct Cluster {
    glm::vec3 centre, radii;
};
struct Leafy {
    Pattern pattern = kBroadleaf;
    glm::vec3 tint{1.0f};
    int cards = 22;
    float cardSize = 1.0f;  // times the cluster's mean radius
};
// A closed knot of bark round a joint (hides where tubes meet at an angle).
void knot(std::vector<Vertex>& out, glm::vec3 c, float radius, const Brush& bark);
void addCrown(std::vector<Vertex>& out, const std::vector<Cluster>& clusters,
              glm::vec3 shadeCentre, int lod, std::uint64_t seed, const Leafy& leafy);

}  // namespace gen::plant
