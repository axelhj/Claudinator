#pragma once

#include "parking_sites.hpp"
#include "plan.hpp"
#include "province.hpp"
#include "rng.hpp"

namespace town::province {

// Fit workplace plots against the kerbs of their own court. This is a
// separate allocation from the normal narrow, road-by-road house lots.
// Otherwise one deep warehouse can strand a 30 m strip along its back.
struct Workplaces {
    std::vector<Plot> courts;
    std::vector<Plot> approaches;

    // A compact service lot beside the outgoing market street. Keep
    // garages and display halls on the larger industrial parcels.
    void serviceLot(const Plan& plan,const Road& street,std::uint64_t id) {
        const auto axis=glm::normalize(street.pts.back()-street.pts.front());
        const auto at=street.pts.front()+axis*50.;
        Plot best;
        double rise=.36;
        for (double hand:{1.,-1.}) {
            Plot p;
            p.hood=1;
            p.zone=grid::Zone::Industrial;
            p.tight=true;
            p.seed=rng::hash(id,0xF0E1);
            p.size={26.,25.};
            p.verge=1.6f;
            p.front=Point(axis.y,-axis.x)*hand;
            p.centre=at-p.front*(street.halfCorridor()+p.verge+p.size.y*.5);
            double lo=1e9,hi=-1e9;
            for (double x:{-10.,0.,10.}) for (double depth:{.4,11.4,22.4}) {
                const auto q=p.centre+p.right()*x+p.front*(p.size.y*.5-depth);
                const auto h=plan.island().ground(q);
                lo=std::min(lo,h);
                hi=std::max(hi,h);
            }
            if (lo>2. && hi-lo<rise) best=p,rise=hi-lo;
        }
        if (best.tight) approaches.push_back(best);
    }

    void block(const std::vector<Road>& streets,int hood,grid::Zone zone,std::uint64_t id) {
        const int half=int(streets.size())/2;
        const int n=half/2;
        const bool works=zone==grid::Zone::Industrial;
        for (int y=0;y<half-1;++y) for (int x=0;x<half-1;++x) {
            const auto& a=streets[y];
            const auto& b=streets[y+1];
            const auto& l=streets[half+x];
            const auto& r=streets[half+x+1];
            const Point lo=Point(std::max(a.pts[x].x,b.pts[x].x)+l.halfCorridor(),
                                 std::max(a.pts[x].y,a.pts[x+1].y)+a.halfCorridor())+1.45;
            const Point hi=Point(std::min(a.pts[x+1].x,b.pts[x+1].x)-r.halfCorridor(),
                                 std::min(b.pts[x].y,b.pts[x+1].y)-b.halfCorridor())-1.45;
            const auto seed=rng::hash(id,0xC4A5,hood,x,y);
            const bool garden=!works && y==n-1 && x==n;
            // Keep a few undivided assembly halls. Pair the remainder
            // across a service yard, or split the lab block four ways.
            const bool whole=garden || (works && seed%4==0);
            const bool wide=hi.x-lo.x>hi.y-lo.y;
            const bool four=!works && !garden && seed%5!=0;
            const int nx=four || (!whole && wide) ? 2 : 1;
            const int ny=four || (!whole && !wide) ? 2 : 1;
            const Point step=(hi-lo)/Point(nx,ny);
            for (int j=0;j<ny;++j) for (int i=0;i<nx;++i) {
                Plot p;
                p.hood=hood;
                p.seed=rng::hash(seed,i,j);
                p.zone=zone;
                p.centre=lo+step*Point(i+.5,j+.5);
                const auto size=step-Point(nx>1 ? 2.4 : 0.,ny>1 ? 2.4 : 0.);
                // Entries line the street the building actually faces.
                // Measure the verge at that door along the bowed kerb.
                const bool side=four ? (i==j)==bool(seed&1) : ny==2;
                if (side && !garden) {
                    const bool east=nx==1 ? x<n : i==1;
                    p.front={east ? 1. : -1.,0.};
                    p.size={size.y,size.x};
                    const auto& edge=east ? r : l;
                    p.verge=float(segmentDistance(p.centre,edge.pts[y],edge.pts[y+1])-
                                  p.size.y*.5-edge.halfCorridor());
                } else {
                    const bool north=ny==1 ? y<n : j==1;
                    p.front={0.,north ? 1. : -1.};
                    p.size=size;
                    const auto& edge=north ? b : a;
                    p.verge=float(segmentDistance(p.centre,edge.pts[x],edge.pts[x+1])-
                                  p.size.y*.5-edge.halfCorridor());
                }
                if (garden) { p.park=true; p.site=PublicSite::Garden; }
                courts.push_back(p);
            }
        }
    }

    // Give the collector linking a workplace to the centre a few service
    // buildings. The open ends allow the existing corner plots to return.
    void approach(const Road& road,int hood,grid::Zone zone,std::uint64_t id) {
        const auto a=road.pts.front(),b=road.pts.back();
        const auto along=glm::normalize(b-a);
        const double length=glm::distance(a,b)-96.;
        const int spans=int(length/39.);
        if (spans<1) return;
        const double pitch=length/spans;
        for (int j=0;j<spans;++j) for (int hand:{-1,1}) {
            Plot p;
            p.hood=hood;
            p.seed=rng::hash(id,0x29BD,hood,hand,j);
            p.zone=zone;
            p.front=Point(along.y,-along.x)*double(hand);
            p.size={pitch-2.4,28.+double(p.seed%9)};
            p.verge=2.2f;
            p.centre=a+along*(48.+pitch*(j+.5))-p.front*(road.halfCorridor()+p.verge+p.size.y*.5);
            if (j==spans/2 && hand==-1 && spans>=4) p.park=true;
            approaches.push_back(p);
        }
    }

    void allocate(std::vector<Plot>& plots,const Plan& plan,const RoadNet& net) const {
        if (courts.empty() && approaches.empty()) return;
        // Frontages beyond the outer street stay in the normal allocator.
        // Our replacements are axis-aligned, so compare against the
        // projected extents of the occasionally rotated peripheral lot.
        const auto touches=[](const Plot& p,const Plot& q) {
            const auto extent=[](const Plot& k) {
                return .5*(glm::abs(k.right())*k.size.x+glm::abs(k.front)*k.size.y);
            };
            return glm::all(glm::lessThan(glm::abs(p.centre-q.centre),extent(p)+extent(q)+1.55));
        };
        std::erase_if(plots,[&](const Plot& p) {
            return std::any_of(courts.begin(),courts.end(),[&](const Plot& q) {
                return p.hood==q.hood && (p.site==PublicSite::Garden || touches(p,q));
            });
        });
        for (const auto& range:{&courts,&approaches}) for (const auto& p:*range) {
            if (p.size.x<20. || p.size.y<20. || p.verge<.8f || !plotClearOfRoads(p,net)) continue;
            bool clear=true;
            for (int k=0;k<=4;++k) {
                const auto q=k==4 ? p.centre : p.corner(k);
                if (plan.island().reservesWater(q,14.) || plan.onAirfield(q,22.)) { clear=false; break; }
            }
            if (!clear) continue;
            const auto occupied=[&](const Plot& q){return touches(p,q);};
            if (p.tight) {
                // A surveyed filling station replaces a generic frontage.
                // Keep an existing civic building or public garden intact.
                if (std::any_of(plots.begin(),plots.end(),[&](const Plot& q) {
                    return (q.civic || q.square || q.park || q.news || q.site!=PublicSite::None) && occupied(q);
                })) continue;
                std::erase_if(plots,occupied);
            } else if (std::any_of(plots.begin(),plots.end(),occupied)) continue;
            plots.push_back(p);
        }
    }
};

} // namespace town::province
