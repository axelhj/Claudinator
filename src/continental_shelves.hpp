#pragma once

#include "noise.hpp"
#include "rng.hpp"
#include "regions.hpp"

#include <algorithm>
#include <cmath>

namespace terrain::outer {

// Satellite plates reach out into the surrounding ocean. The same seed
// determines the sea lanes seen on the atlas, from a ship and in flight.
inline double shelfIslands(std::uint64_t seed,glm::dvec2 at,double coast) {
    constexpr double edge=.5*town::kChartSpan;
    const auto offset=glm::abs(at)/edge;
    if (std::min(offset.x,offset.y)<.105 || std::max(offset.x,offset.y)>.999) return coast;
    const auto salt=rng::hash(seed,0xCE47,int(at.x<0.),int(at.y<0.));
    Rng r(salt);
    if (r.uniform()<.21f) return coast;
    const double major=r.uniform(.137f,.323f),minor=major*r.uniform(.37f,.85f);
    const auto centre=glm::dvec2{r.uniform(.48f,.837f),r.uniform(.48f,.837f)};
    const auto d=offset-centre;
    const double radius=glm::length(d);
    if (radius>major*1.35) return coast;
    const double angle=r.uniform(-3.14f,3.14f);
    const glm::dvec2 u(std::cos(angle),std::sin(angle)),v(-u.y,u.x);
    const auto q=glm::dvec2(glm::dot(d,u)/major,glm::dot(d,v)/minor);
    const double bend=r.uniform(-.51f,.51f);
    double island=1.-glm::length(glm::dvec2(q.x,q.y+bend*(q.x*q.x-.22)));
    if (island<-.85) return coast;
    const auto sample=at/(minor*edge);
    island+=(1.-glm::smoothstep(.42,.85,-island))*(.67*noise::fbm(salt,sample*1.24,4)+.26*noise::fbm(salt+1,sample*5.7,4));
    if (r.chance(.42f))
        island=std::min(island,std::abs(q.x+.12+.24*q.y+.2*noise::gradient(salt+2,sample*2.7))-.066);
    // Fade at the chart boundaries and across the axes. Never leave a
    // raw cut along a quadrant edge, even at the largest plate radius.
    const double boundary=std::min({(major*1.34-radius)*edge,(std::min(offset.x,offset.y)-.11)*edge,
                                 (.965-std::max(offset.x,offset.y))*edge+340000.*noise::fbm(salt+3,at/821000.,4)});
    double shore=std::min(boundary,island*minor*edge);
    if (std::abs(shore)<112000.)
        shore+=(1.-glm::smoothstep(53000.,112000.,std::abs(shore)))*
            (47000.*noise::fbm(salt+4,at/91000.,4)+7100.*noise::fbm(salt+5,at/16200.,4));
    shore=std::min({shore,(major*1.35-radius)*edge-3100.,
                    (std::min(offset.x,offset.y)-.105)*edge-3100.,
                    (.999-std::max(offset.x,offset.y))*edge-3100.});
    return std::max(coast,shore);
}

} // namespace terrain::outer
