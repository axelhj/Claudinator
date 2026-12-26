#pragma once

#include "plots.hpp"
#include "rng.hpp"

namespace town {

// Reserve sites on actual street segments before filling the remaining
// frontage. Check both sides in case a route or an inlet crosses the block.
template<class Builder>
void reservePublicSites(Builder& builder) {
    for (std::size_t i=1;i<builder.hoods.size();++i) {
        const auto& hood=builder.hoods[i];
        if (hood.site==PublicSite::None) continue;
        glm::dvec2 size;
        switch (hood.site) {
            case PublicSite::Plaza: size=hood.oldTown ? glm::dvec2(34.,28.) : glm::dvec2(62.,48.); break;
            case PublicSite::Paseo: size={116.,26.}; break;
            case PublicSite::Garden: size={80.,70.}; break;
            case PublicSite::Arena: size={124.,94.}; break;
            case PublicSite::Mall: size={129.,88.}; break;
            default: continue;
        }
        Plot p;
        p.hood=int(i);
        p.zone=grid::Zone::Downtown;
        p.site=hood.site;
        p.park=p.site==PublicSite::Garden;
        p.seed=rng::hash(builder.island.seed(),0xCA1A,int(hood.centre.x),int(hood.centre.y));
        double best=1e9;
        Plot chosen;
        for (const auto& road : builder.net.roads) {
            if (road.hood!=p.hood) continue;
            for (std::size_t j=1;j<road.pts.size();++j) {
                const auto a=road.pts[j-1], b=road.pts[j];
                const auto length=glm::distance(a,b);
                if (length<size.x*.68+12.) continue;
                const auto normal=glm::dvec2(b.y-a.y,a.x-b.x)/length;
                for (double scale : {1.,.82,.68}) {
                    p.size=size*scale;
                    if (length<p.size.x+12.) continue;
                    for (double side : {1.,-1.}) {
                        p.front=side*normal;
                        p.centre=(a+b)*.5-p.front*(road.halfCorridor()+p.verge+p.size.y*.5);
                        const double score=glm::length(p.centre-hood.centre)+(1.-scale)*1400.;
                        if (score>=best || !builder.broadSite(p)) continue;
                        chosen=p;
                        best=score;
                    }
                }
            }
        }
        if (best<1e9) builder.add(chosen);
    }
}

} // namespace town
