#pragma once

#include "layout.hpp"
#include "rng.hpp"

#include <algorithm>
#include <cmath>

namespace town {

// Only the small, streamed country villages have a single neighbourhood
// on a rural tile. Its market survives the copy into the housing cache.
inline bool marketVillage(const LayoutTile& tile) {
    return tile.use==District::Rural && tile.hoods.size()==1 && tile.hoods.front().village &&
           tile.hoods.front().site==PublicSite::Plaza;
}

inline const Plot* marketPlot(const LayoutTile& tile) {
    if (marketVillage(tile))
        for (const auto& plot:tile.plots)
            if (plot.site==PublicSite::Plaza) return &plot;
    return nullptr;
}

inline bool marketCandidate(std::uint64_t seed,glm::ivec2 cell) {
    return rng::hash(seed,0xCA7E,cell.x,cell.y)%3==0;
}

// Keep the through roads intact. An existing village loop has two
// surveyed connections to the local network. Reserve one of its housing
// plots for a compact open market, with homes alongside the stalls.
inline void planCountryMarket(LayoutTile& village,const terrain::Island& land) {
    if (village.streets.roads.empty() || !marketCandidate(land.seed(),village.cell)) return;
    auto& lane=village.streets.roads.front();
    const auto& line=lane.pts;
    const auto onLane=[&](const Plot& p) {
        const auto gate=p.centre+p.front*(p.size.y*.5+p.verge+lane.halfCorridor());
        for (std::size_t k=1;k<line.size();++k)
            if (segmentDistance(gate,line[k-1],line[k])<.01) return true;
        return false;
    };
    Plot* market=nullptr;
    double best=1.e9;
    int frontages=0;
    for (auto& p:village.plots) {
        if (!onLane(p)) continue;
        ++frontages;
        const double slope=slopeAt(land,p.centre);
        const double score=glm::distance(p.centre,line[line.size()/2])+slope*1600.;
        if (slope<.075 && score<best) {
            market=&p;
            best=score;
        }
    }
    if (!market || frontages<3) return;
    const bool dirt=rng::hash(land.seed(),0xCA7F,village.cell.x,village.cell.y)%5!=0;
    const double width=dirt ? 5.2 : 5.8;
    for (auto& p:village.plots) {
        p.zone=grid::Zone::Residential;
        if (onLane(p)) p.verge+=float(lane.halfCorridor()-.5*width);
    }
    lane.dirt=dirt;
    lane.width=width;
    lane.sidewalk=0.;
    market->square=true;
    market->site=PublicSite::Plaza;
    village.hoods.front().site=PublicSite::Plaza;
}

}
