#pragma once

#include "plan.hpp"
#include "rng.hpp"

namespace town {

// The survey and the streamed buildings must agree on which gaps in
// the two rows are vacant. Keep the RNG state for the villa variant.
struct RiverLot {
    glm::dvec2 at;
    Rng rng;
};

inline std::optional<RiverLot> riverLot(const RiverSite& site,std::uint64_t seed,int row,int i) {
    const auto cell=layoutAt(site.meadow());
    Rng r(rng::hash(rng::hash(seed,0x5249,cell.x,cell.y),row,i));
    if (r.chance(.19f)) return {};
    const glm::dvec2 along(site.front.y,-site.front.x);
    const double u=23.*i+11.5*row+r.uniform(-2.f,2.f);
    const auto at=site.bank+along*u-site.front*(45.+38.*row+r.uniform(-6.f,6.f));
    return RiverLot{at,r};
}

inline std::optional<double> cottageWater(const terrain::Island& land,glm::dvec2 at) {
    const auto hit=land.watershed().sample(at);
    if (!hit || hit->signedBankDistance<29. || hit->signedBankDistance>124. ||
        land.ground(at)<hit->surface+.65) return {};
    return hit->surface;
}

}
