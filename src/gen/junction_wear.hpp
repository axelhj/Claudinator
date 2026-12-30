#pragma once

#include "gen/junction_stitch.hpp"

namespace gen::roadparts::stitch {

// The material tile follows each incoming road's UVs, including its
// direction of travel. At a shared crossing the overlay (repaired strips,
// tyre tracks and utility covers) instead fades to one world-space finish.
// This vertex channel is unused on near asphalt, leaving distant road paint
// and apron identifiers intact.
inline constexpr unsigned kCrossingWear=0x4A430000u;

struct Wear {
    glm::vec2 node;
    float level, radius, falloff;
    float amount(glm::vec3 p) const {
        if (std::abs(p.y-level)>3.f) return 0.f;
        const auto d=squared(WalkClearance::flat(p)-node);
        return 1.f-glm::smoothstep(radius*radius,falloff*falloff,d);
    }
};

inline Sample heightAt(const PavementRange& range,const WalkClearance& clearance,glm::vec2 p) {
    Sample best{.04f,0.f};
    for (auto k=range.stripFirst;k<range.stripEnd;++k) {
        const auto& s=clearance.strips[k];
        if (s.cap || squared(glm::clamp(p,s.lo,s.hi)-p)>best.gap2) continue;
        const auto h=project(s,p);
        if (h.gap2<best.gap2) best=h;
        if (best.gap2==0.f) break;
    }
    return best;
}

inline void wearAtCrossings(std::vector<Vertex>& out,const JunctionLayout& layout,const WalkClearance& clearance) {
    using Grid=WalkClearance;
    std::array<std::vector<Wear>,Grid::side*Grid::side> bins;
    for (const auto& approach:layout.ranges) {
        if (approach.road->dirt) continue;
        for (const auto& m:approach.mouths) {
            if (m.alongside) continue;
            const auto& through=layout.ranges[m.through];
            const auto a=heightAt(approach,clearance,m.node),b=heightAt(through,clearance,m.node);
            if (a.gap2>=.04f || b.gap2>=.04f || std::abs(a.height-b.height)>(m.shared ? 3.2f : 1.15f)) continue;
            const auto w=float(approach.road->width+through.road->width)*.5f;
            const auto broad=float(std::max(approach.road->width,through.road->width));
            const float radius=std::min(26.f,std::max({.79f*w,.51f*m.overlap,.55f*broad}));
            const float extent=radius+std::clamp(w,5.f,14.f);
            const auto lo=m.node-extent,hi=m.node+extent;
            for (int j=Grid::bin(lo.y);j<=Grid::bin(hi.y);++j)
                for (int i=Grid::bin(lo.x);i<=Grid::bin(hi.x);++i)
                    bins[j*Grid::side+i].push_back({m.node,b.height,radius,extent});
        }
    }
    for (auto k=layout.cornerFirst;k<out.size();++k) {
        auto& v=out[k];
        if (v.material!=unsigned(Material::Asphalt) || v.windowId || v.normal.y<.3f) continue;
        const auto& local=bins[Grid::bin(v.pos.z)*Grid::side+Grid::bin(v.pos.x)];
        float weight=0.f;
        for (const auto& mark:local) weight=std::max(weight,mark.amount(v.pos));
        if (weight>0.f) v.windowId=kCrossingWear|unsigned(std::round(255.f*weight));
    }
}

}
