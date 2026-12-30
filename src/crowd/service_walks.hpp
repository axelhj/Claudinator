#pragma once

#include "crowd/sidewalks.hpp"
#include "gen/armoury.hpp"
#include "gen/cell.hpp"
#include "gen/parcel_geometry.hpp"
#include "gen/parcel_bend.hpp"
#include "gen/parcel_ground.hpp"

#include <algorithm>
#include <optional>

namespace crowd::service {

inline constexpr double kHalfWidth=.61,kSingleFile=.35;
inline double walkWidth(const gen::Placement& p) {
    return p.outline.curved() && gen::parcel::alleyWidth(p.outline)<1.35f ? kSingleFile : kHalfWidth;
}

// A service passage leaves and returns to a single pavement. Use both
// real gates rather than taking the nearest street to the lot centre,
// which could be across an intersection or even on the opposite kerb.
struct Gates {
    int lane;
    double enter,leave;
    int side;
};

inline double station(const traffic::Lane& l,glm::dvec2 gate) {
    double best=.44,station=-1.;
    for (std::size_t k=1;k<l.pts.size();++k) {
        const auto v=town::closestOnSegment(gate,l.pts[k-1],l.pts[k]);
        const auto d=glm::distance(gate,v);
        if (d>=best) continue;
        best=d;
        station=l.at[k-1]+glm::distance(v,l.pts[k-1]);
    }
    return station;
}

inline std::optional<Gates> gates(const traffic::Lanes& walks,const town::Plot& p) {
    const auto at=p.centre+p.front*(p.size.y*.5+p.verge);
    const auto c=grid::cellAt(at.x,at.y);
    const int hand=p.seed&1u ? -1 : 1;
    const auto side=p.right()*double(hand);
    const auto first=at+side*(p.size.x*.5-gen::parcel::kGateInset),last=at-(first-at);
    for (int z:{0,-1,1}) for (int x:{0,-1,1}) {
        const auto it=walks.byCell.find(grid::key({c.x+x,c.z+z}));
        if (it==walks.byCell.end()) continue;
        for (int id:it->second) {
            const auto& l=walks.lanes[id];
            if (l.link || !l.roadSide || l.length()<p.size.x-1.) continue;
            const auto d=l.pts.front()-at;
            const auto reach=l.length()+l.halfWidth+.5;
            if (glm::dot(d,d)>reach*reach) continue;
            const auto offset=p.front*l.halfWidth;
            const auto begin=station(l,first+offset);
            if (begin<1.35 || glm::dot(l.dir(begin),side)>-.98) continue;
            const auto end=station(l,last+offset);
            if (end>l.length()-1.35 || end<begin+10. || glm::dot(l.dir(end),side)>-.98) continue;
            if (std::abs(end-begin-glm::distance(first,last))>.55) continue;
            return Gates{id,begin,end,hand};
        }
    }
    return {};
}

// Work down the middle of the tapered side passages. Round each corner
// out in the lane, with a bias towards the back house beside a basement
// stair. Walkers never have to squeeze between a wall and the stair rail.
inline std::vector<glm::dvec2> path(const town::Plot& lot,int hand,const gen::Placement& front,
                                    const gen::Placement& back) {
    using namespace gen;
    if (front.outline.shape!=town::Profile::StreetWing || back.outline.shape!=town::Profile::RearWing ||
        front.plot!=back.plot || std::abs(front.base-back.base)>1.8f) return {};
    const auto site=parcel::pavingRing(front);
    const auto house=front.outline.ring(front.footprint.min,front.footprint.max);
    std::optional<parcel::Bend> bend;
    if (front.outline.curved()) bend.emplace(front,back);
    const float frontWall=house[2].y;
    const float backWall=bend ? bend->rows.front().south.y : -back.footprint.min.y;
    const float clearEdge=frontWall-(armoury::fits(front) ? armoury::width : 0.f);
    const float mid=.5f*(clearEdge+backWall);
    const auto side=[&](float z) {
        const auto wall=glm::mix(house[1].x,house[2].x,(z-house[1].y)/(frontWall-house[1].y));
        const auto edge=glm::mix(site[1].x,site[2].x,(z-site[1].y)/(site[2].y-site[1].y));
        return .5f*(wall+edge);
    };
    const float mouth=site[0].y-.91f,corner=side(frontWall);
    const glm::vec2 half[]{
        {side(mouth),mouth},{side(frontWall+.74f),frontWall+.74f},
        {corner-.04f,frontWall-.23f},{corner-.36f,mid+.32f},
        {bend ? bend->rows.front().centre().x+.62f : corner-1.08f,mid}
    };
    std::vector<glm::dvec2> lane;
    lane.reserve(2*std::size(half)+(bend ? 5 : 0));
    const auto minimum=bend ? std::min(1.02f,.5f*parcel::alleyWidth(front.outline)-.07f) : 1.02f;
    const auto add=[&](glm::vec2 q) {
        if (!site.contains(q,.85f) ||
            parcel::distance(front.footprint,front.outline,q)<minimum ||
            parcel::distance(back.footprint,back.outline,-q)<minimum) return false;
        lane.push_back(lot.centre+lot.right()*double(q.x)+lot.front*double(q.y));
        return true;
    };
    for (auto q:half) if (!add({q.x*hand,q.y})) return {};
    if (bend) {
        for (const auto& section:bend->rows) {
            const auto q=section.centre();
            if (!add({q.x*hand,q.y})) return {};
        }
    }
    for (auto i=std::size(half);i>0;--i) {
        const auto q=half[i-1];
        if (!add({-q.x*hand,q.y})) return {};
    }
    return lane;
}

template<class Join>
void passages(const town::Plan& plan,const town::LayoutTile& tile,const traffic::Lanes& walks,Join join) {
    for (std::size_t i=0;i<tile.plots.size();++i) {
        const auto& lot=tile.plots[i];
        if (lot.outline.shape!=town::Profile::Court) continue;
        const auto g=gates(walks,lot);
        if (!g) continue;
        // A sloping lot can be occupied by one continuous foundation
        // instead. Only use the route if both buildings were placed.
        const auto sites=gen::planCell(plan,grid::cellAt(lot.centre.x,lot.centre.y));
        for (std::size_t j=0;j+1<sites.size();++j) {
            if (sites[j].plot!=-int(i)-2) continue;
            auto pts=path(lot,g->side,sites[j],sites[j+1]);
            if (pts.empty()) continue;
            traffic::Lane lane;
            lane.pts=std::move(pts);
            lane.speed=kWalkSpeed;
            lane.halfWidth=walkWidth(sites[j]);
            traffic::measure(lane);
            join(*g,std::move(lane));
            break;
        }
    }
}

} // namespace crowd::service
