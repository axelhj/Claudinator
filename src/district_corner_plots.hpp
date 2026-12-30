#pragma once

#include "district_polygon.hpp"
#include "plots.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace town::blocks {

inline Plot cornerApron(const Plot& corner) {
    Plot result=corner;
    result.cornerShop=false;
    result.centre+=corner.front*((corner.size.y+corner.verge)*.5);
    result.size={corner.size.x-.8,corner.verge};
    return result;
}

// A cut-back corner and two short terraces form three occupied fronts.
// Use the actual angle at this vertex for both the shop setback and its
// wings. Each has a separate foundation, entrance, collision and interior.
struct Corner {
    glm::dvec2 apex{},inward{};
    std::array<glm::dvec2,2> along{};
    double sine=0.,cosine=0.;

    Corner(const Polygon& ring,int i) {
        apex=ring.outer[i].corner;
        const int n=ring.count;
        along[0]=glm::normalize(ring.outer[(i+n-1)%n].corner-apex);
        along[1]=glm::normalize(ring.outer[(i+1)%n].corner-apex);
        inward=glm::normalize(along[0]+along[1]);
        cosine=glm::dot(inward,along[0]);
        sine=std::sqrt(std::max(0.,1.-cosine*cosine));
    }

    // The usual rectangular frontage setback is measured perpendicular
    // to the street. Project both corners onto the two pavement normals.
    double setback(double width) const {
        const double reserve=Polygon::corridor+kPlotGap+.4;
        return (.5*width*cosine+reserve*(sine+cosine))/sine;
    }

    Plot shop(int owner,glm::dvec2 size,int floors,std::uint64_t seed) const {
        Plot p;
        p.zone=grid::Zone::Downtown;
        p.hood=owner;
        p.cornerShop=true;
        p.rowFloors=std::uint8_t(floors);
        p.seed=seed;
        p.size=size;
        p.front=-inward;
        const double depth=setback(size.x);
        p.centre=apex+inward*(depth+size.y*.5);
        p.verge=float(depth-Polygon::corridor/sine);
        return p;
    }

    template<class Builder>
    void wings(Builder& b,const Plot& front) const {
        const auto half=front.size*.5;
        const double start=(setback(front.size.x)+front.size.y)*cosine+half.x*sine+2.10;
        for (int side:{0,1}) {
            const auto axis=along[side];
            const auto normal=glm::normalize(inward-cosine*axis);
            double distance=start;
            for (int i=0;i<2;++i) {
                Plot p;
                p.hood=front.hood;
                p.zone=front.zone;
                p.seed=rng::hash(front.seed,0xF11E,side,i);
                Rng r(p.seed);
                p.size={r.uniform(9.6f,15.2f),r.uniform(11.8f,16.9f)};
                p.front=-normal;
                p.rowFloors=std::uint8_t(std::max(2,int(front.rowFloors)-r.range(0,1)));
                p.verge=1.30f;
                const auto floor=apex+axis*(distance+p.size.x*.5);
                p.centre=floor+normal*(p.size.y*.5+Polygon::corridor+p.verge);
                if (i ? !b.fits(p) || !b.roomy(p) : !b.broadSite(p)) break;
                b.add(p);
                distance+=p.size.x+(b.hoods[p.hood].mediterranean ? .83 : 0.);
            }
        }
    }
};

template<class Builder>
void cornerPlots(Builder& b) {
    for (int owner=1;owner<int(b.hoods.size());++owner) {
        const auto& h=b.hoods[owner];
        if (!h.polygonSides) continue;
        const auto seed=b.island.seed();
        const Polygon polygon(h,seed);
        for (int i=0;i<polygon.count;++i) {
            const Corner corner(polygon,i);
            const auto key=rng::hash(Polygon::seed(h,seed),0xAF12,i);
            Rng r(key);
            const int floors=h.suburb ? r.range(2,3) : r.range(3,6);
            const double width=std::clamp(7.+corner.sine*7.+r.uniform(-.6f,.6f),10.,14.6);
            const double depth=r.uniform(12.4f,16.5f);
            for (const auto size:{glm::dvec2{width,depth},{9.9,11.8}}) {
                const auto shop=corner.shop(owner,size,floors,key);
                if (!b.broadSite(shop)) continue;
                // Do not turn a cut-through or the entrance to a park
                // into a privately occupied forecourt.
                const auto edge=shop.centre+shop.front*(size.y*.5);
                const auto curb=edge+shop.front*(shop.verge-1.);
                if (!b.clearOfRoads(curb,.1) || !b.clearOfRoads((curb+edge)*.5,.8)) continue;
                b.add(shop);
                corner.wings(b,shop);
                break;
            }
        }
    }
}

} // namespace town::blocks
