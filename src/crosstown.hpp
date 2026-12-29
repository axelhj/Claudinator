#pragma once

#include "interchange_paths.hpp"
#include "intercity.hpp"
#include "plan.hpp"
#include "road_bends.hpp"

#include <algorithm>
#include <cmath>

namespace town::crosstown {
using Point=glm::dvec2;

// Run a chord between two existing city roads across an inbound regional
// route. A district will insert the exact tie point when it streams in.
// Reserve enough uninterrupted road either side for all four slip lanes.
struct Arm {
    double length=0.;
    Point end{};
};

inline Arm terminal(const std::vector<const MetroRoad*>& city,Point pivot,Point dir) {
    Arm arm;
    // Extend by 0.05 mm for the inclusive segment test, well inside the
    // district joiner's 1 mm snap distance.
    const auto far=pivot+dir*5400.;
    for (const auto* road:city) {
        const auto hit=segmentCross(pivot,far,road->a,road->b);
        if (!hit || (arm.length && hit->x*5400.>=arm.length)) continue;
        const auto delta=road->b-road->a;
        const bool square=std::abs(glm::dot(dir,glm::normalize(delta)))<.83;
        const double ends=std::min(hit->y,1.-hit->y)*glm::length(delta);
        arm.length=hit->x*5400.;
        arm.end=square && ends>38. ? pivot+dir*(arm.length+.00005) : pivot;
    }
    if (arm.length<560. || arm.end==pivot) return {};
    return arm;
}

inline bool connects(const Plan& plan,Point pivot,const Arm& arm,std::vector<Point>& points) {
    int count=int(std::ceil(arm.length/38.));
    points.push_back(pivot);
    const auto& land=plan.island();
    double previous=land.ground(pivot);
    for (int j=1;j<=count;++j) {
        const auto p=glm::mix(pivot,arm.end,double(j)/count);
        const auto height=land.ground(p);
        if (height<3. || std::abs(previous-height)>kMetroHighwayGrade*arm.length/count ||
            land.shore(p)<28. || plan.waterReserved(p,21.) || plan.onAirfield(p,45.) ||
            plan.onHarbour(p,32.) || plan.nearRail(p,30.)) return false;
        points.push_back(p);
        previous=height;
    }
    return true;
}

// The interchange, slips and final city tie-in stay on their surveyed
// tangents. Use only unconstrained stretches of long arms for variation.
// Reject the whole change if a street or a steep bank lies in the way.
inline void sweep(const Plan& plan,const std::vector<const MetroRoad*>& city,const Arm& arm,
                  bool local,std::vector<Point>& points) {
    constexpr double lead=680., exit=230.;
    if (arm.length<lead+exit+620.) return;
    const auto normal=interchange::right(glm::normalize(arm.end-points.front()));
    const auto seed=rng::hash(plan.seed(),0xCA11,int(arm.end.x),int(arm.end.y));
    const auto turns=bends(arm.length-lead-exit,Rng(seed),local ? kArterialBends : kMotorwayBends);
    const auto& land=plan.island();
    auto path=points;
    for (std::size_t k=1;k+1<path.size();++k) {
        const double s=arm.length*k/(path.size()-1);
        path[k]+=normal*bendOffset(turns,s-lead);
        if (path[k]==points[k] && path[k-1]==points[k-1]) continue;
        const auto p=path[k];
        const double h=land.ground(p),len=glm::distance(p,path[k-1]);
        if (h<3. || std::abs(h-land.ground(path[k-1]))>len*kMetroHighwayGrade ||
            land.shore(p)<28. || plan.waterReserved(p,21.) || plan.onAirfield(p,45.) ||
            plan.onHarbour(p,32.) || plan.nearRail(p,30.)) return;
        for (const auto* road:city)
            if (segmentDistance(p,road->a,road->b)<36.) return;
    }
    points.swap(path);
}

inline void add(const Plan& plan,RoadNet& net) {
    const auto& cities=plan.metro().metros();
    const auto existing=net.roads.size();
    std::vector<Point> built;
    for (std::size_t city=0;city<cities.size() && built.size()<12;++city) {
        const auto& metro=cities[city];
        const auto salt=rng::hash(plan.seed(),0xC175,city);
        if (metro.radius<4800. || salt%5==0) continue;
        std::vector<const MetroRoad*> streets;
        for (auto& s:plan.metro().roads()) if (s.metro==city) streets.push_back(&s);
        if (streets.size()<2) continue;
        struct Site { double score; Point at,dir; bool motorway; };
        std::vector<Site> sites;
        for (std::size_t i=0;i<existing;++i) {
            const auto& r=net.roads[i];
            if (!r.continental || !r.highwayRoute() || r.dirt || r.pts.size()<3) continue;
            const double reach=metro.radius*.87;
            const auto mid=metro.centre;
            if (i<net.bounds.size() && !net.near(i,mid,reach)) continue;
            interchange::Path path(r);
            double last=-1.e6;
            for (std::size_t j=1;j+1<r.pts.size();++j) {
                const double s=path.arc[j],d=glm::distance(mid,r.pts[j]);
                if (d>reach || d<metro.radius*.15 || s<550. || s+550.>path.arc.back() || s-last<190.) continue;
                const auto chord=path.at(s+340.)-path.at(s-340.);
                if (glm::length(chord)<672.) continue;
                last=s;
                const double rank=std::abs(d-metro.radius*.47)+(r.kind==RoadKind::Highway ? 0. : reach*.38);
                sites.push_back({rank,r.pts[j],interchange::right(glm::normalize(chord)),r.kind==RoadKind::Highway});
            }
        }
        std::stable_sort(sites.begin(),sites.end(),[](auto& a,auto& b){return a.score<b.score;});
        for (const auto& site:sites) {
            const auto p=site.at;
            if (std::any_of(built.begin(),built.end(),[&](Point q){return glm::distance(p,q)<12500.;})) continue;
            bool accepted=false;
            for (double angle:{0.,.21,-.21,.39,-.39}) {
                const auto u=site.dir*std::cos(angle)+interchange::right(site.dir)*std::sin(angle);
                const auto a=terminal(streets,p,-u), b=terminal(streets,p,u);
                if (!a.length || !b.length || a.length+b.length<1950.) continue;
                // Keep the crossing and approaches clear of metro streets
                // which are generated independently of the regional graph.
                if (std::any_of(streets.begin(),streets.end(),[&](const auto* road) {
                    return segmentDistance(p,road->a,road->b)<350.;
                })) break;
                std::vector<Point> left,right;
                if (!connects(plan,p,a,left) || !connects(plan,p,b,right)) continue;
                const bool local=site.motorway && salt%3==0;
                sweep(plan,streets,a,local,left);
                sweep(plan,streets,b,local,right);
                std::reverse(left.begin(),left.end());
                left.insert(left.end(),right.begin()+1,right.end());
                Road link{local ? RoadKind::Arterial : RoadKind::Highway,
                          local ? kIntercityArterialWidth : kHighwayWidth,0.,-1,false,std::move(left),0,-1};
                link.continental=link.intercity=link.crosstown=true;
                net.roads.push_back(std::move(link));
                built.push_back(p);
                accepted=true;
                break;
            }
            if (accepted) break;
        }
    }
}

inline std::optional<Point> diamondCentre(const RoadNet& net) {
    for (const auto& road:net.roads) if (road.crosstown) {
        Point p(0);
        int count=0;
        for (const auto& ramp:net.roads) if (ramp.slip)
            for (auto q:{ramp.pts.front(),ramp.pts.back()})
                if (std::find(road.pts.begin(),road.pts.end(),q)!=road.pts.end()) {p+=q; ++count;}
        if (count==4) return p/4.;
    }
    return {};
}

}
