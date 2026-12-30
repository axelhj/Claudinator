#pragma once
#include "junction.hpp"
#include "roads.hpp"
#include <algorithm>

namespace town {

// The survey inserts vertices wherever a bridge changes section. They
// look like convenient village turn-offs, but the parapet and the raised
// pavement continue right through them. Keep one carriageway plus room
// to turn clear of each landing. Use the same keys as RoadComponents so
// a coincident vertex on another route cannot reintroduce a bad anchor.
inline JunctionSet blockedVillageAnchors(const RoadNet& net) {
    JunctionSet occupied;
    for (const auto& deck:net.viaducts) {
        const auto& road=net.roads[deck.road];
        const double room=std::max(16.,road.width+3.);
        double arc=0.;
        for (std::size_t k=0;k<road.pts.size();++k) {
            if (k) arc+=glm::distance(road.pts[k],road.pts[k-1]);
            if (arc>deck.s1+room) break;
            if (arc>=deck.s0-room) occupied.emplace(road.pts[k]);
        }
    }
    return occupied;
}
}
