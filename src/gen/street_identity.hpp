#pragma once

#include "junction.hpp"
#include "layout.hpp"

namespace gen {

// RoadRef::seedId is also the permanent road's index for surface and
// traffic queries. Preserve it for those lookups, but place the same
// cars, signs and shrubs when a neighbouring province changes the index.
inline std::uint64_t streetIdentity(const town::RoadRef& ref,bool streamed) {
    if (!streamed || ref.road->pts.empty()) return ref.seedId;
    const auto& road=*ref.road;
    const town::JunctionKey start(road.pts.front()),end(road.pts.back());
    return rng::hash(0x711D,int(road.kind),start.x,start.z,end.x,end.z);
}

} // namespace gen
