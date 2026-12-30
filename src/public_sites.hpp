#pragma once

#include "plots.hpp"
#include "rng.hpp"

namespace town {



template<class Builder>
void reservePublicSites(Builder& builder) {
    for (std::size_t i=0;i<builder.hoods.size();++i) {
        const auto& hood=builder.hoods[i];
        auto site=hood.site;
        if(site==PublicSite::None && !hood.village && !hood.oldTown && hood.zone!=grid::Zone::Industrial) {
            const bool seaside=builder.island.shore(hood.centre)<2200.;
            const bool centre=hood.zone==grid::Zone::Downtown;
            if((seaside || centre) && std::none_of(builder.out.begin(),builder.out.end(),[&](const auto& p){
                return p.site==PublicSite::Paseo && glm::distance(hood.centre,p.centre)<(seaside?860.:1650.);
            })) site=PublicSite::Paseo;
        }
        if(site==PublicSite::None) continue;
        glm::dvec2 size;
        switch (site) {
            case PublicSite::Plaza: size=hood.oldTown ? glm::dvec2(34.,28.) : glm::dvec2(62.,48.); break;
            case PublicSite::Paseo: size=hood.avenue?glm::dvec2(108.,36.):glm::dvec2(80.,34.); break;
            case PublicSite::Garden: size={80.,70.}; break;
            case PublicSite::Arena: size={124.,94.}; break;
            case PublicSite::Mall: size={129.,88.}; break;
            default: continue;
        }
        Plot p;
        p.hood=int(i);
        p.zone=site==PublicSite::Paseo?hood.zone:grid::Zone::Downtown;
        p.site=site;
        p.park=p.site==PublicSite::Garden;
        p.seed=rng::hash(builder.island.seed(),0xCA1A,int(hood.centre.x),int(hood.centre.y));
        double best=1e9;
        Plot chosen;
        for (const auto& road : builder.net.roads) {
            if (road.hood!=p.hood || (site==PublicSite::Paseo && road.sidewalk<=0.)) continue;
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

// A rail corridor, runway or waterfront can remove a designated site after
// the block plan is made. Reuse an already cleared, walkable lot so a city
// centre can retain a planted public garden without moving a street.
inline void centreGarden(std::vector<Plot>& plots,const std::vector<Neighbourhood>& hoods,
                         const terrain::Island& land) {
    if (std::any_of(plots.begin(),plots.end(),[](const auto& p){return p.site==PublicSite::Garden;})) return;
    Plot* garden=nullptr;
    double best=0;
    for (auto& p:plots) {
        if (p.hood<=0 || p.square || p.civic || p.news || p.flex || p.site!=PublicSite::None ||
            p.parking!=ParkingUse::None || p.rowFloors || p.tight || p.size.x<22. || p.size.y<20.) continue;
        const auto& h=hoods[p.hood];
        if (h.village || h.suburb || h.oldTown || !(h.dense || h.zone==grid::Zone::Downtown)) continue;
        const double area=p.size.x*p.size.y;
        const double score=std::min(area,4800.)+(p.park ? 6400. : 0.)-glm::distance(p.centre,h.centre)*.5;
        if (score<=best) continue;
        double low=land.ground(p.centre),high=low;
        for(int i=0;i<4;++i) {
            const double y=land.ground(p.corner(i));
            low=std::min(low,y);
            high=std::max(high,y);
        }
        if (high-low>2.8 || low<2.) continue;
        garden=&p;
        best=score;
    }
    if (garden) {
        garden->site=PublicSite::Garden;
        garden->park=true;
    }
}

}
