#pragma once

#include "gen/road_bend.hpp"

namespace gen::roadparts {

// Carry the taper along the motorway, even over multiple short chords.
// The white edge meets the avenue stripe, the shoulder meets the back
// of its sidewalk and both yellow lines converge on the centre line.
struct MotorwayMerge {
    struct End {
        double half=0.,edge=0.;
        bool sidewalk=false;
    };
    End start{},end{};
    double length=0.,run=0.;

    double weight(double arc) const {
        if (start.half && arc<run) return town::mergeWeight(arc,run);
        if (end.half && length-arc<run) return town::mergeWeight(length-arc,run);
        return 0.;
    }
    double bankLimit(double arc,double limit) const {
        // The ungraded sidewalk has a fixed 1.6 m bank. Bring the wider
        // motorway fill into it over the last few road sections.
        const auto cap=[&](End e,double distance) {
            if (e.sidewalk) limit=std::min(limit,kBank+.14*distance);
        };
        cap(start,arc);
        cap(end,length-arc);
        return limit;
    }
    double offset(double arc,double x) const {
        const double w=weight(arc);
        if (!w) return x;
        const auto& target=arc<run ? start : end;
        const double d=std::abs(x);
        constexpr double half=town::kHighwayWidth*.5;
        double to;
        if (d>=half) to=target.half+(d-half);
        else if (d>=8.5) to=glm::mix(target.edge,target.half,(d-8.5)/(half-8.5));
        else if (d>=1.5) to=glm::mix(.14,target.edge,(d-1.5)/7.);
        else to=.14*d/1.5;
        return std::copysign(glm::mix(d,to,w),x);
    }
};

inline MotorwayMerge motorwayEnds(glm::dvec2 origin,const town::Plan* plan,const town::Road& r,
                                  const Near* near=nullptr) {
    MotorwayMerge merge;
    if (r.kind!=RoadKind::Highway || r.slip || r.pts.size()<2 || r.pts.front()==r.pts.back()) return merge;
    const auto find=[&](std::size_t i) -> MotorwayMerge::End {
        const auto node=r.pts[i];
        const auto d=glm::abs(node-origin-grid::kCellSize*.5)-grid::kCellSize*.5;
        const double distance=std::max(d.x,d.y);
        if (distance>town::kMergeRun+80.) return {};
        const auto sample=[&](const Near& roads) -> MotorwayMerge::End {
            const auto join=connection(roads,r,i);
            if (!join.paired || !join.mate || !town::motorwayMerge(r,*join.mate,-glm::dot(join.a,join.b)) ||
                roads.raisedAt(&r,node)) return {};
            return {join.mate->halfCorridor(),join.mate->width*.5-.4,join.mate->sidewalk>0.};
        };
        // The next cell may have the motorway but no part of its feeder.
        // Query the endpoint itself so the two cells agree on the taper.
        if (near && (distance<=kPaveReach || !plan)) return sample(*near);
        const auto view=plan->roadsNear(node-1.,node+1.);
        Near local;
        local.net=&plan->roads();
        for (const auto& ref:view.roads) local.roads.push_back(ref.road);
        return sample(local);
    };
    merge.start=find(0);
    merge.end=find(r.pts.size()-1);
    if (!merge.start.half && !merge.end.half) return merge;
    for (std::size_t i=1;i<r.pts.size();++i) merge.length+=glm::distance(r.pts[i-1],r.pts[i]);
    merge.run=std::min(town::kMergeRun,merge.length*.5);
    return merge;
}

} // namespace gen::roadparts
