#pragma once

#include "gen/road_junction.hpp"
#include "gen/walk_clearance.hpp"

#include <span>

namespace gen::roadparts {

// Both owners of an edge must fit the same tangent. A complex node up
// to 40 m away can sample sections within 23 m of its centre, including
// the half-width and midpoint ownership offset of the outermost strip.
inline constexpr double kJoinSamples = 40. + 23. + 12. + .5*kRoadPiece;

// A connection is between physical surfaces, not just between map nodes.
// The nominated through road retains its actual cut lines and markings.
// Each secondary approach has its own reach for skew and compound joins.
struct Mouth {
    std::size_t through;
    glm::vec2 node;                     // relative to this mesh cell
    float overlap, blend;
    bool shared;                        // a topological join, including ramp feet
    bool surveyed=false;                // both arms use one surveyed plane before clipping
    bool alongside=false;               // overlap without a centreline crossing
};

struct PavementRange {
    const town::Road* road;
    std::size_t first, end, stripFirst, stripEnd;
    std::vector<Mouth> mouths{};
};

// All indices refer to the unmodified cell mesh. The contact halo contains
// sections owned by neighbouring cells, but never emits those sections.
struct JunctionLayout {
    std::vector<PavementRange> ranges;
    std::size_t cornerFirst=0;
    std::vector<std::size_t> crests; // bank tops follow the road, toes stay buried
    void discover(const Near&, glm::dvec2 origin, std::span<const TerminalJunction>);
    void stitch(std::vector<Vertex>&, const WalkClearance&) const;
    void build(Ctx&,const Near&,std::span<const TerminalJunction>);
};

}
