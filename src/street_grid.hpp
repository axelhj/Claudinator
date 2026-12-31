#pragma once

#include "esplanade.hpp"

namespace town {
struct GridStyle {
    float block0, block1, pitch0, pitch1;
    double width, sidewalk, extent;
};
inline std::vector<double> gridLines(Rng& r, const GridStyle& g) {
    const double h = r.uniform(g.block0, g.block1) * 0.5;
    std::vector<double> o{-h, h};
    while (o.front() > -g.extent) o.insert(o.begin(), o.front() - r.uniform(g.pitch0, g.pitch1));
    while (o.back() < g.extent) o.push_back(o.back() + r.uniform(g.pitch0, g.pitch1));
    return o;
}

// Carry the avenue through several blocks of one grid. The transverse
// streets stay narrow, with a full-width crossing between gardens.
// In ordinary centres leave both sides of the civic square unchanged.
inline int avenueRow(const terrain::Island& land,const Neighbourhood& h,const std::vector<double>& rows) {
    if (h.oldTown || h.village || h.zone==grid::Zone::Industrial) return -1;
    const auto seed=rng::hash(land.seed(),0xE591A,std::llround(h.centre.x),std::llround(h.centre.y));
    if (!h.avenue && (!land.regional() || h.zone!=grid::Zone::Downtown || seed%3==0)) return -1;
    const int first=int(std::lower_bound(rows.begin(),rows.end(),0.)-rows.begin());
    const int gap=h.avenue ? 0 : 1;
    return (seed&16u) ? first+gap : first-1-gap;
}
}
