#pragma once

#include "gen/placement.hpp"
#include "grid.hpp"
#include "gen/parcel_windows.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <span>
#include <vector>

namespace gen::backlane {

using Point=glm::dvec2;
inline constexpr double reach=4.2,minimumRun=4.;

inline bool urban(const Placement& p) {
    return p.facility==Facility::None && !p.dealership() && !p.fuel && !p.services &&
           !p.desert && !p.mewsStep && (p.type==BuildingType::Office || p.type==BuildingType::Loft ||
           p.type==BuildingType::HighRise || p.type==BuildingType::RowHouse);
}

struct Wall {
    Point start,end,along;
    double length;
    int face;

    Point at(Point axis,double distance) const {
        return start+along*((distance-glm::dot(start,axis))/glm::dot(along,axis));
    }
};

struct Site {
    Point centre,low,high;
    double radius;
    std::uint64_t seed;
    int index;
    std::array<Wall,6> walls{};
    int count=0;

    explicit Site(const Placement& p,Point origin={},int owner=-1):seed(p.seed),index(owner) {
        const auto polygon=p.outline.ring(p.footprint.min,p.footprint.max);
        const auto front=Point(p.forward),side=Point(front.y,-front.x);
        centre=origin+Point(p.centre);
        radius=glm::length(glm::max(glm::abs(Point(p.footprint.min)),glm::abs(Point(p.footprint.max))));
        const auto world=[&](Point q) { return centre+side*q.x+front*q.y; };
        low=high=world(polygon[0]);
        for (int face=1;face<polygon.count;++face) {
            const auto corner=world(polygon[face]);
            low=glm::min(low,corner);
            high=glm::max(high,corner);
            if (p.partyWalls&(1u<<face)) continue;
            if (p.carport!=Carport::None && face==1) continue;
            // Keep the intended courtyards, winding alleys, front
            // doors and the short chamfers of corner shops intact.
            if (p.outline.paired() && face!=1 && face!=polygon.count-1) continue;
            if (parcel::returnShop(p.outline,face)) continue;
            const auto a=corner,b=world(polygon.next(face));
            const double length=glm::distance(a,b);
            if (length>=minimumRun) walls[count++]={a,b,(b-a)/length,length,face};
        }
    }
};

struct Gap {
    Point a,b,c,d; // a to b follows the left wall, c to d the right.
    double length,width0,width1;
    int left,right;
    double leftRun,rightRun;
    Point at(double t,double section) const {
        return glm::mix(glm::mix(a,b,t),glm::mix(c,d,t),section);
    }
    double width(double t) const { return glm::mix(width0,width1,t); }

    bool covers(Point q,double margin) const {
        const Point start=(a+c)*.5,delta=q-start,axis=((b+d)*.5-start)/length;
        const double x=glm::dot(delta,axis);
        if (x< -margin || x>length+margin) return false;
        const double offset=delta.x*axis.y-delta.y*axis.x;
        return std::abs(offset)<width(std::clamp(x/length,0.,1.))*.5+margin;
    }
};

// Bisect the opposing walls, then clip to their actual common run.
// End widths differ along a bend. Neither end can extend round a
// corner into an open frontage or into an unrelated yard.
template<class Visit>
inline void between(const Site& x,const Site& y,Visit visit) {
    const auto v=y.centre-x.centre;
    const auto limit=x.radius+y.radius+reach;
    if (glm::dot(v,v)>limit*limit) return;
    for (int i=0;i<x.count;++i) for (int j=0;j<y.count;++j) {
        const auto& a=x.walls[i];
        const auto& b=y.walls[j];
        if (glm::dot(a.along,b.along)>-.94) continue;
        const auto axis=glm::normalize(a.along-b.along);
        const Point normal(-axis.y,axis.x);
        const double first=std::max(glm::dot(a.start,axis),glm::dot(b.end,axis));
        const double last=std::min(glm::dot(a.end,axis),glm::dot(b.start,axis));
        if (last-first<minimumRun) continue;
        const auto start=a.at(axis,first),end=a.at(axis,last);
        const auto opposite=b.at(axis,first),finish=b.at(axis,last);
        const double lo=glm::dot(opposite-start,normal),hi=glm::dot(finish-end,normal);
        if (std::min(lo,hi)<.15 || std::max(lo,hi)>reach) continue;
        visit(Gap{start,end,opposite,finish,last-first,lo,hi,a.face,b.face,a.length,b.length});
    }
}


// Sweep the cell in a fixed order even when neighbours arrived on
// different workers. Use absolute double coordinates to preserve the
// exact intersection at each end across a cell seam.
template<class Visit>
inline void each(std::vector<Site>& sites,Visit visit) {
    std::sort(sites.begin(),sites.end(),[](const auto& a,const auto& b) {
        if (a.low.x!=b.low.x) return a.low.x<b.low.x;
        if (a.low.y!=b.low.y) return a.low.y<b.low.y;
        return a.seed<b.seed;
    });
    for (std::size_t i=0;i<sites.size();++i) {
        const auto& a=sites[i];
        for (std::size_t j=i+1;j<sites.size();++j) {
            const auto& b=sites[j];
            if (b.low.x>a.high.x+reach) break;
            if (a.low.y>b.high.y+reach || b.low.y>a.high.y+reach || a.seed==b.seed) continue;
            between(a,b,[&](const auto& gap){visit(a,b,gap);});
        }
    }
}

inline std::vector<Gap> paths(std::span<const Placement> buildings) {
    std::vector<Site> sites;
    for (const auto& p:buildings) if (urban(p)) sites.emplace_back(p);
    std::vector<Gap> result;
    each(sites,[&](const Site&,const Site&,const Gap& lane){result.push_back(lane);});
    return result;
}

template<class Neighbour>
inline std::vector<std::uint8_t> screens(grid::CellCoord cell,std::span<const Placement> buildings,
                                         Neighbour neighbour) {
    std::vector<Site> sites;
    const auto origin=grid::cellOrigin(cell);
    for (std::size_t i=0;i<buildings.size();++i)
        if (urban(buildings[i])) sites.emplace_back(buildings[i],origin,int(i));
    if (sites.empty()) return {};
    const auto count=sites.size();
    constexpr double side=grid::kCellSize;
    for (int z=-1;z<=1;++z) for (int x=-1;x<=1;++x) {
        if (x==0 && z==0) continue;
        const grid::CellCoord next{cell.x+x,cell.z+z};
        const auto base=grid::cellOrigin(next);
        // Keep a margin for the footprint of a building whose
        // centre belongs to the neighbouring cell.
        const auto near=[&](const Site& b) {
            constexpr double margin=64.+reach;
            return glm::all(glm::greaterThan(b.high,base-margin)) &&
                   glm::all(glm::lessThan(b.low,base+side+margin));
        };
        if (std::none_of(sites.begin(),sites.begin()+count,near)) continue;
        for (const auto& p:neighbour(next)) if (urban(p)) {
            const Site b(p,base);
            if (glm::all(glm::greaterThan(b.high,origin-reach-64.)) &&
                glm::all(glm::lessThan(b.low,origin+side+reach+64.))) sites.push_back(b);
        }
    }
    std::vector<std::uint8_t> masks;
    each(sites,[&](const Site& a,const Site& b,const Gap& gap) {
        // A short overlap at one corner leaves the open wall intact.
        const auto mask=[&](int owner,int face,double run) {
            if (owner<0 || gap.length<.51*run) return;
            if (masks.empty()) masks.resize(buildings.size());
            masks[owner]|=std::uint8_t(1u<<face);
        };
        mask(a.index,gap.left,gap.leftRun);
        mask(b.index,gap.right,gap.rightRun);
    });
    return masks;
}

}
