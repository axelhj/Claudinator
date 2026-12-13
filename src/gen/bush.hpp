// Bush and shrub meshes (pure, no GL), model space standing on the origin, like the trees in
// gen/tree.hpp. Bushes are only drawn near (LOD 0); their LOD 1 mesh is empty.
#pragma once

#include "scene.hpp"

#include <cstdint>
#include <vector>

namespace gen {

// Round bush: 3-5 overlapping clusters of small leaves on the ground, 0.8-1.6 m high.
std::vector<Vertex> roundBush(std::uint64_t seed, int lod);
// Azalea: a round bush covered in blossoms (pink, white, red or magenta by seed).
std::vector<Vertex> azalea(std::uint64_t seed, int lod);
// Palmetto: fan leaves on thin stalks fanning out of the ground, about 1-1.5 m.
std::vector<Vertex> palmetto(std::uint64_t seed, int lod);
// Grass tuft: three crossed cut-out cards of blades, about 1 m across and 0.35 m high.
std::vector<Vertex> grassTuft(std::uint64_t seed, int lod);
std::vector<Vertex> reedClump(std::uint64_t seed, int lod);
// Crops (LOD 0 only; +x along the row): a clump of stalks 0.8 m tall and a metre long over two
// rows (kCropRow apart), and a leafy head (cabbage, lettuce) with outer leaves.
std::vector<Vertex> cropStalks(std::uint64_t seed, int lod);
std::vector<Vertex> cropHead(std::uint64_t seed, int lod);

}  // namespace gen
