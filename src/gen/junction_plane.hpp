#pragma once

#include "gen/junction_wear.hpp"
#include "junction.hpp"

namespace gen::roadparts::stitch {

// With several terminating carriageways, pairwise matching alone can
// depend on which fragment of a third approach survived clipping. Fit
// one local plane from the actual sections at a complex intersection.
struct JunctionPlane {
    glm::vec2 node{};
    float radius=0.f;
    float level=0.f;
    glm::vec2 rise{};
    std::vector<std::size_t> roads;

    void include(std::size_t i) {
        if (std::find(roads.begin(),roads.end(),i)==roads.end()) roads.push_back(i);
    }

    bool solve(const JunctionLayout& layout,const WalkClearance& clearance) {
        if (roads.size()<3) return false;
        float widest=0.f,altitude=0.f,total=0.f;
        for (auto i:roads) {
            const auto& road=layout.ranges[i];
            const auto best=heightAt(road,clearance,node);
            if (best.gap2>=.04f) continue;
            const auto width=float(road.road->width);
            const float weight=width*(road.road->grade ? 3.f : 1.f);
            widest=std::max(widest,width);
            altitude+=best.height*weight;
            total+=weight;
        }
        if (total==0.f) return false;
        level=altitude/total;
        radius=std::clamp(.94f*widest,6.f,23.f);
        // Least squares over mouth centre points and shoulders captures
        // both longitudinal grades and crossfall. Bound ill-conditioned
        // nearly parallel approaches with a weak horizontal prior.
        glm::mat2 system(12.f);
        glm::vec2 moment(0.f);
        for (auto i:roads) {
            const auto& road=layout.ranges[i];
            const float weight=road.road->grade ? 2.f : 1.f;
            const auto point=[&](glm::vec2 p,float h,float w) {
                const auto d=p-node;
                if (squared(d)>radius*radius || std::abs(h-level)>3.f) return;
                system+=w*glm::outerProduct(d,d);
                moment+=w*(h-level)*d;
            };
            for (auto k=road.stripFirst;k<road.stripEnd;++k) {
                const auto& s=clearance.strips[k];
                if (s.cap) continue;
                const auto& p=s.points;
                const auto& h=s.levels;
                const float length=glm::distance(p[0],p[1]);
                if (length<.001f) continue;
                const auto w=weight*length;
                for (int j:{0,1}) {
                    point((p[j]+p[3-j])*.5f,(h[j]+h[3-j])*.5f,w);
                    point(p[j],h[j],.18f*w);
                    point(p[3-j],h[3-j],.18f*w);
                }
            }
        }
        rise=glm::inverse(system)*moment;
        const auto magnitude=glm::length(rise);
        if (magnitude>.135f) rise*=.135f/magnitude;
        return true;
    }

    float extent() const { return radius+std::max(7.f,radius*.65f); }
    bool near(glm::vec2 a,glm::vec2 b) const {
        return squared(glm::clamp(node,a,b)-node)<extent()*extent();
    }
};

inline std::vector<std::vector<JunctionPlane>> planes(const JunctionLayout& layout,const WalkClearance& clearance) {
    std::vector<JunctionPlane> patches;
    town::JunctionMap<std::size_t> byNode;
    for (std::size_t i=0;i<layout.ranges.size();++i)
        for (const auto& m:layout.ranges[i].mouths) {
            if (!m.shared) continue;
            const auto [it,first]=byNode.try_emplace(town::JunctionKey(m.node),patches.size());
            if (first) patches.emplace_back().node=m.node;
            auto& patch=patches[it->second];
            patch.include(i);
            patch.include(m.through);
        }
    std::vector<std::vector<JunctionPlane>> byRoad(layout.ranges.size());
    // Corner fans precede individual approach ranges. Keep each plane
    // just once for these independent pieces.
    byRoad.emplace_back();
    for (auto& plane:patches) if (plane.solve(layout,clearance)) {
        for (auto i:plane.roads) byRoad[i].push_back(plane);
        byRoad.back().push_back(std::move(plane));
    }
    return byRoad;
}

inline void matchPlane(Vertex& v,std::span<const JunctionPlane> patches,float lift) {
    float weight=0.f,peak=0.f,sum=0.f;
    for (const auto& p:patches) {
        const auto d=WalkClearance::flat(v.pos)-p.node;
        if (squared(d)>=p.extent()*p.extent()) continue;
        const float h=p.level+glm::dot(p.rise,d)+lift;
        if (std::abs(v.pos.y-h)>3.2f) continue;
        const float w=1.f-glm::smoothstep(p.radius,p.extent(),glm::length(d));
        peak=std::max(w,peak);
        sum+=w*h;
        weight+=w;
    }
    if (weight>0.f) v.pos.y=glm::mix(v.pos.y,sum/weight,peak);
}

} // namespace gen::roadparts::stitch
