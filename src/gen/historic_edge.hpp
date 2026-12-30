#pragma once

#include "roads.hpp"

#include <optional>

namespace gen::stone {

// Fit the public edge of a frontage to its actual street. Requiring both
// the right offset and the correct tangent rejects roads passing behind a
// house and crossing roads at the end of the block.
struct StreetEdge {
    std::size_t segment;
    double sign,len,along;
    glm::dvec2 axis;
};

inline std::optional<StreetEdge> matchStreet(const town::Road& road,glm::dvec2 edge,glm::dvec2 front) {
    if (road.hood<0 || road.sidewalk<=0. || road.grade || road.layer) return {};
    const auto& path=road.pts;
    for (std::size_t i=0;i+1<path.size();++i) {
        const auto d=path[i+1]-path[i];
        const double len=glm::length(d);
        if (len<2.) continue;
        const auto axis=d/len;
        if (std::abs(glm::dot(front,axis))>.0001) continue;
        const auto rel=edge-path[i];
        const double t=glm::dot(rel,axis);
        if (t<0 || t>len || std::abs(glm::dot(rel,front)+road.halfCorridor())>.012) continue;
        const double sign=front.x*axis.y-front.y*axis.x>0 ? 1. : -1.;
        return StreetEdge{i,sign,len,t,axis};
    }
    return {};
}

} // namespace gen::stone
