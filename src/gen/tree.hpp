// Tree meshes (pure, no GL), in model space standing on the origin (the trunk sinks a little
// below 0 so it meets sloping ground). LOD 0 is the full tree: trunk with a root flare, a
// leader and branches (closed at the joints by bark knots) out to leaf clusters, each an
// inner see-through leaf shell with leaf cards through it (plant::addCrown). LOD 1 is the tree from far: no
// branches or cards, a few clusters as coarse see-through leaf shells round dark cores (pines
// a dark cone in four tiers of needle shells). Both LODs of one seed share their shape
// (clusters are drawn before anything that depends on the LOD).
#pragma once

#include "scene.hpp"

#include <cstdint>
#include <vector>

namespace gen {

// Round-crowned deciduous tree, 8-12 m.
std::vector<Vertex> broadleafTree(std::uint64_t seed, int lod);
// Southern live oak: short thick trunk, great limbs reaching out low and wide under a flat,
// broad crown of small leaves, Spanish moss hanging from the limbs. 9-12 m high, ~20 m across.
std::vector<Vertex> liveOak(std::uint64_t seed, int lod);
// Feather palm: slender curved trunk 7-12 m, a boot of old leaf bases, drooping fronds.
std::vector<Vertex> palmTree(std::uint64_t seed, int lod);
// Conifer: straight trunk, tiers of needle masses narrowing to the tip, 12-18 m.
std::vector<Vertex> pineTree(std::uint64_t seed, int lod);

}  // namespace gen
