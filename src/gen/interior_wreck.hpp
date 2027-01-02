#pragma once

#include "gen/interior.hpp"
#include "gen/roof_damage.hpp"
#include "gen/blast_openings.hpp"
#include "rng.hpp"

namespace gen {

inline bool wreckedLevel(const InteriorPlan& p,int level) {
    const auto& f=p.floors[level];
    return std::any_of(p.breaches.begin(),p.breaches.end(),[&](const auto& b){
        return !b.glassOnly && b.bottom==f.base && b.top==f.top;
    });
}

inline void finishSlab(const InteriorPlan& p,int level,std::vector<Vertex>& mesh,
                       std::size_t first,const Surface* finish) {
    const auto exposed=[&](int i) {
        return i>=0 && i<int(p.floors.size()) &&
               (wreckedLevel(p,i) || fire::slabGone(p.breaches,p.floors[i].top));
    };
    const bool above=finish && exposed(level),below=exposed(level-1);
    for (auto k=first;k<mesh.size();++k) {
        auto& v=mesh[k];
        const bool burned=v.normal.y>.5f ? above : v.normal.y<-.5f ? below : above || below;
        if (burned) {
            v.windowId=0;
            blast::finishDeck(v);
        } else if (finish && v.normal.y>.5f) {
            v.material=std::uint32_t(finish->material);
            v.color=finish->tint;
            v.uv={v.pos.x,-v.pos.z};
        }
    }
}

inline std::vector<Footprint> slabOpenings(const InteriorPlan& p,int floor) {
    std::vector<Footprint> holes;
    if (floor<=0) return holes;
    // Angular slabs are emitted as prisms instead of interior blocks.
    if (p.outline.angular() && floor<=int(p.floors.size()))
        for (const auto& cut:p.breaches)
            if (cut.roof && cut.top==p.floors[floor-1].top) holes.push_back(roof::opening(cut));
    if (floor>=int(p.floors.size())+int(p.roofParapet>0)) return holes;
    if (floor<int(p.floors.size()) && fire::slabGone(p.breaches,p.floors[floor].base))
        holes.push_back(p.floors[floor].bounds.inset(blast::rim));
    if (p.stairs) holes.push_back(*p.stairs);
    if (p.atrium && floor < p.atriumStoreys) holes.push_back(*p.atrium);
    return holes;
}

// Clip both interior lining and wall collision to the same horizontal circles
// used by the exterior. Subtract intervals in turn so overlapping hits never
// leave an invisible barrier down the middle of an opening.
template<class Emit>
void intactWall(const InteriorPlan& p,const Wall& wall,float level,float a,float b,const Emit& emit) {
    if (p.breaches.empty()) return emit(a,b);
    std::vector<glm::vec2> intervals{{a,b}};
    for (const auto& breach:p.breaches) {
        if (breach.glassOnly) continue;
        if (level<=breach.bottom || level>=breach.top) continue;
        const auto d=breach.hit-wall.frame.origin;
        const float gap=glm::dot(d,wall.frame.out);
        if (std::abs(gap)>=breach.radius) continue;
        const float width=std::sqrt(breach.radius*breach.radius-gap*gap);
        const float x=glm::dot(d,wall.frame.right);
        std::vector<glm::vec2> kept;
        for (auto v:intervals) {
            if (v.x<x-width) kept.push_back({v.x,std::min(v.y,x-width)});
            if (v.y>x+width) kept.push_back({std::max(v.x,x+width),v.y});
        }
        intervals.swap(kept);
    }
    for (auto v:intervals) emit(v.x,v.y);
}

template<class Block>
void wreckFloor(const InteriorPlan& p,int level,float base,float ceiling,Block block) {
    const auto& bounds=p.floors[level].bounds;
    Rng r(rng::hash(p.seed,level,0xCE11));
    const auto size=bounds.size();
    constexpr Surface ash{Material::Concrete,{.23f,.20f,.17f}};
    constexpr Surface rust{Material::Brick,{.27f,.15f,.09f}};
    if (!p.outline.angular()) blast::supports(p,level,[&](glm::vec3 lo,glm::vec3 hi){block(lo,hi,ash,true,false);});
    if (fire::slabGone(p.breaches,p.floors[level].base)) return;
    if (p.stairs) {
        const auto& h=*p.stairs;
        const auto low=h.min+.015f,high=h.max-.015f;
        const float step=(high.x-low.x)/5.f;
        for (int i=0;i<5;++i) {
            const float top=glm::mix(base,ceiling,r.uniform(.68f,.95f));
            block({low.x+step*i,base-.12f,low.y},{low.x+step*(i+1),top,high.y},ash);
        }
        for (int i=0;i<55;++i) {
            const auto v=glm::mix(low,high,glm::vec2(r.uniform(0,1),r.uniform(0,1)));
            const float h=r.uniform(base+.18f,ceiling-.18f);
            block({v.x-.32f,h-.15f,v.y-.32f},{v.x+.32f,h+.16f,v.y+.32f},i%3 ? ash : rust,false);
        }
    }
    for (int i=0,n=std::clamp(int(size.x*size.y*.4f),35,380);i<n;++i) {
        const auto at=glm::mix(bounds.min+.85f,bounds.max-.85f,glm::vec2(r.uniform(0,1),r.uniform(0,1)));
        if (p.outline.angular() && !parcel::inside(bounds,p.outline,at,.72f)) continue;
        if (p.atrium && level<p.atriumStoreys && at==glm::clamp(at,p.atrium->min,p.atrium->max)) continue;
        const float w=r.uniform(.09f,.48f),d=r.uniform(.08f,.52f);
        const float height=r.uniform(.04f,.28f);
        Surface chunk=i%5 ? ash : rust;
        chunk.tint*=r.uniform(.35f,1.3f);
        block({at.x-w,base,at.y-d},{at.x+w,base+height,at.y+d},chunk,false);
    }
}

}
