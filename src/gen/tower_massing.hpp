#pragma once

#include "gen/tower_style.hpp"

#include <array>

namespace gen::towers {

// These cuts are fractions of the width and depth at the previous level.
// Never trim a floor so far that the continuous stair and lift core is lost.
inline Footprint terrace(Footprint box,Style s,int step,float minimum) {
    glm::vec2 low,high;
    switch (s) {
        case Style::Deco:    low={.085f,.115f}; high=low; break;
        case Style::Sail:    low={.215f,.035f}; high={.024f,.085f}; break;
        case Style::Arcade:  low={.055f,.05f}; high={.055f,.205f}; break;
        case Style::Truss:   low={.13f,.032f}; high={.13f,.032f}; break;
        case Style::Pagoda:  low={.115f,.115f}; high=low; break;
        case Style::Lantern: low={.152f,.063f}; high=low; break;
        case Style::Twins:   low={.035f,.156f}; high=low; break;
        default: return box;
    }
    if (step%2 && (s==Style::Truss || s==Style::Lantern)) {
        std::swap(low.x,low.y);
        std::swap(high.x,high.y);
    }
    if (step && s==Style::Twins) {
        low={.31f,.035f};
        high={.025f,.035f};
    }
    const auto size=box.size();
    const auto cut=glm::min(size,glm::max(size-minimum,glm::vec2(0))/(low+high));
    return {box.min+low*cut,box.max-high*cut};
}

inline int tiers(const HighRiseParams& p,Style s,Footprint box,float minimum) {
    int count=1;
    const int limit=std::min(p.floors/2,p.floors<10 ? 2 : 3);
    while (count<limit) {
        const auto next=terrace(box,s,count-1+int(p.podium),minimum);
        if (glm::any(glm::lessThan(box.size()-next.size(),glm::vec2(.65f)))) break;
        box=next;
        ++count;
    }
    return count;
}

// Side galleries and vertical service bays occupy part of the terrace.
// Each interval is measured in the local frame of the inset wall.
struct Wing {
    int face;
    Frame frame;
    float left,right,depth,height;
    LocalBox bounds() const {
        const auto a=frame.at(left,0.f),b=frame.at(right,height,depth);
        return {glm::min(a,b),glm::max(a,b)};
    }
};

// Interior physics replaces the exterior bodies. Keep the projections
// solid there too, leaving gaps where a storey has collapsed.
template<class Plan,class Block>
void solidWing(const Wing& wing,const Plan& plan,std::size_t first,const Block& block) {
    auto box=wing.bounds();
    constexpr Surface fill{Material::Concrete};
    if (plan.breaches.empty()) return block(box.min,box.max,fill,true,false);
    for (std::size_t j=first;j<plan.floors.size();++j) {
        const auto& floor=plan.floors[j];
        if (j>first && !floor.storey) break;
        if (wreckedLevel(plan,int(j))) continue;
        box.min.y=floor.base;
        box.max.y=floor.top;
        block(box.min,box.max,fill,true,false);
    }
}

template<class Visit>
void wings(Style s,const HighRiseSection& floor,Footprint below,Visit visit) {
    if (s==Style::Classic || floor.base<=0.f) return;
    const auto& box=floor.box;
    const auto wall=footprintWalls(box.min,box.max,floor.base);
    const auto a=box.min-below.min,b=below.max-box.max;
    const std::array<float,4> space{b.y,b.x,a.y,a.x};
    const auto h=facadeHeight(floor.facade);
    for (int face=0;face<4;++face) {
        const float gap=space[face];
        if (gap<.86f) continue;
        const auto& side=wall[face];
        const auto add=[&](float start,float end,float extent=1.f) {
            const float depth=std::min(gap-.23f,6.f)*extent;
            visit(Wing{face,side.frame,start*side.width,end*side.width,depth,h});
        };
        switch (s) {
            case Style::Deco:
                add(.27f,.73f,.55f);
                break;
            case Style::Sail:
                if (face==3) add(.18f,.78f);
                if (face==0) add(.64f,.96f,.86f);
                break;
            case Style::Arcade:
                if (face==0) { add(.015f,.29f); add(.71f,.985f); }
                else if (face==2) add(.31f,.69f,.68f);
                break;
            case Style::Truss:
                if (face%2) { add(.015f,.17f); add(.83f,.985f); }
                break;
            case Style::Pagoda:
                if (face%2==0) add(.29f,.71f,.76f);
                break;
            case Style::Lantern:
                add(.24f,.76f);
                break;
            case Style::Twins:
                if (face%2==0) { add(.01f,.445f); add(.555f,.99f); }
                break;
            default: break;
        }
    }
}

}
