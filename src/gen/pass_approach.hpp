#pragma once

#include "gen/road_parts.hpp"
#include "mountain_grade.hpp"

namespace gen::roadparts {

// A graded pass can end on a through road following the raw hillside.
// Fit the same crossfall on both sides of that T before intersecting the
// pavement strips. Sampling only the owning cell's triangles leaves a
// step across the other lane where an oblique mouth straddles the seam.
struct PassApproach {
    glm::dvec2 node,rise;
    double level,arc,overlap;
    double height(glm::dvec2 p) const { return level+glm::dot(p-node,rise); }
};

inline std::vector<PassApproach> passApproaches(const Ctx& c,const Near& near,const town::Road& r) {
    std::vector<PassApproach> result;
    const bool spur=town::mountainRoad(r);
    if (!spur && (r.kind!=RoadKind::Arterial || r.hood>=0 || r.sidewalk>0.)) return result;
    const auto lo=c.origin-40.,hi=c.origin+grid::kCellSize+40.;
    for (const auto* pass:near.roads) {
        if (spur ? pass!=&r : !town::mountainRoad(*pass)) continue;
        const auto& line=pass->pts;
        for (bool back:{false,true}) {
            const auto node=back ? line.back() : line.front();
            if (glm::any(glm::lessThan(node,lo)) || glm::any(glm::greaterThan(node,hi))) continue;
            if (!spur && std::find(r.pts.begin(),r.pts.end(),node)==r.pts.end()) continue;
            const auto s=back ? town::arcLength(*pass,node) : 0.;
            const auto axis=glm::normalize((back ? line[line.size()-2] : line[1])-node);
            const double level=pass->gradeAt(s);
            const double slope=(pass->gradeAt(s+(back ? -16. : 16.))-level)/16.;
            glm::dmat2 system(.12);
            glm::dvec2 sum(0.);
            const auto include=[&](glm::dvec2 d,double grade) {
                system+=glm::outerProduct(d,d);
                sum+=d*grade;
            };
            include(axis,slope);
            double overlap=7.;
            bool connected=false;
            for (const auto* parent:near.roads) {
                if (parent->kind!=RoadKind::Arterial || parent->hood>=0 || parent->pts.size()<3) continue;
                const auto it=std::find(parent->pts.begin()+1,parent->pts.end()-1,node);
                if (it==parent->pts.end()-1) continue;
                const auto at=parent->grade ? town::arcLength(*parent,node) : 0.;
                for (int dir:{-1,1}) {
                    const auto v=glm::normalize(it[dir]-node);
                    const auto y=parent->grade ? parent->gradeAt(at+dir*12.) : town::roadHeight(c.island,node+v*12.);
                    include(v,(y-level)/12.);
                    const double sine=std::abs(axis.x*v.y-axis.y*v.x);
                    overlap=std::max(overlap,std::min(11.,6./std::max(.1,sine)));
                }
                connected=true;
            }
            if (!connected) continue;
            auto rise=glm::inverse(system)*sum;
            const double tilt=glm::length(rise);
            if (tilt>.13) rise*=.13/tilt;
            const double h=level+liftOf(pass->kind)+town::kLayerLift*pass->layer;
            result.push_back({node,rise,h,spur ? s : town::arcLength(r,node),overlap});
        }
    }
    return result;
}

}
