// Tree meshes (pure, no GL), in model space standing on the origin (the trunk sinks a little
// below 0 so it meets sloping ground). LOD 0 is the full tree: trunk with a root flare, a
// leader and branches out to leaf clusters, each a dark lumpy leaf mass under cut-out leaf
// cards. LOD 1 is the same tree from far: no branches, no cards, fuller masses. Both LODs of
// one seed share their shape (clusters are drawn before anything that depends on the LOD).
#pragma once

#include "scene.hpp"

#include <cstdint>
#include <vector>

namespace gen {

// Round-crowned deciduous tree, 8-12 m.
std::vector<Vertex> broadleafTree(std::uint64_t seed, int lod);

}  // namespace gen
