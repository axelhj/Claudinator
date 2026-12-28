#pragma once

#include "fx/particles.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <span>

namespace smoke {

struct Source {
    glm::dvec3 at;
    float strength;
    // Unclocked sources have already developed their full plume.
    float age=120.f, opacity=1.f;
};

// Render separately from the short-lived simulation particles. A forest fire
// must leave room for nearby flames, sparks, shattering glass and gunfire.
inline constexpr int kMaxColumns=32, kPuffs=28;
inline constexpr float kMaxRange=65000.f;
inline constexpr glm::vec2 kWind{1.6f,.7f};

namespace detail {

struct Cluster {
    glm::dvec3 sum{};
    double heat=0, visible=0, maturity=0;
    void add(const Source& source) {
        const double energy=double(source.strength)*source.strength;
        const double active=energy*std::min(1.f,source.opacity);
        const double rise=std::clamp(source.age/(12.+5.*source.strength),0.,1.);
        sum+=source.at*active;
        heat+=energy;
        visible+=active;
        maturity+=active*rise*(2.-rise);
    }
};
struct Column {
    glm::dvec3 origin;
    float strength, weight, range, priority, growth, lift;
    std::uint64_t seed;
};

inline std::vector<Column> columns(std::span<const Source> sources,glm::dvec3 eye) {
    // At altitude or across the valley, merge individual fires into their
    // neighbourhood's plume. Crossfade the two fixed grids as the eye moves.
    using Tile=std::pair<int,int>;
    std::map<Tile,Cluster> local, district;
    const auto tile=[](glm::dvec3 p,double width) {
        return Tile(int(std::floor(p.x/width)),int(std::floor(p.z/width)));
    };
    for (const auto& source : sources) {
        if (!(source.strength>0.f && std::isfinite(source.strength) && source.opacity>0.f)) continue;
        const double d=glm::distance(source.at,eye);
        if (!(d<kMaxRange+300.)) continue;
        if (d<1750.) local[tile(source.at,20.)].add(source);
        if (d>360.) district[tile(source.at,160.)].add(source);
    }

    std::vector<Column> result;
    result.reserve(local.size()+district.size());
    const auto collect=[&](const auto& grid,bool distant) {
        for (const auto& [cell,group] : grid) {
            const auto at=group.sum/group.visible;
            const float opacity=float(group.visible/group.heat);
            const float growth=float(group.maturity/group.visible);
            const float s=float(std::min(5.8,std::sqrt(group.heat)));
            const float range=float(glm::distance(eye,at));
            const float reach=std::min(kMaxRange,2500.f+11000.f*s);
            const float far=glm::smoothstep(600.f,1550.f,range);
            const float weight=opacity*(distant ? far : 1.f-far)*(1.f-glm::smoothstep(.48f*reach,reach,range));
            if (weight<.002f) continue;
            const auto seed=rng::hash(0x584552u,cell.first,cell.second,int(distant));
            const float priority=weight*s/std::sqrt(1.f+range*.001f);
            result.push_back({at,s,weight,range,priority,growth,.39f*(1.f-opacity),seed});
        }
    };
    collect(local,false);
    collect(district,true);
    if (result.size()<=kMaxColumns) return result;

    // Reserve a sightline in each direction before filling by prominence.
    // Hundreds of burning trees nearby should not hide a different battle.
    std::stable_sort(result.begin(),result.end(),[](auto& a,auto& b){return a.priority>b.priority;});
    std::array<bool,16> seen{};
    std::vector<Column> selected;
    selected.reserve(kMaxColumns);
    for (auto& column : result) {
        const auto d=column.origin-eye;
        const auto sector=int(std::floor(std::atan2(d.z,d.x)*2.54647909+8.))&15;
        if (seen[sector]) continue;
        seen[sector]=true;
        selected.push_back(column);
        column.weight=0;
    }
    for (const auto& column : result) {
        if (selected.size()>=kMaxColumns) break;
        if (column.weight>0) selected.push_back(column);
    }
    return selected;
}

inline void emit(std::vector<fx::Particle>& out,const Column& column,glm::dvec3 eye,double seconds) {
    Rng rng(column.seed);
    const float s=column.strength;
    const float height=s*(46.f+32.f*s);
    const auto downwind=glm::normalize(kWind);
    const auto across=glm::vec2(-downwind.y,downwind.x);
    const float start=rng.uniform(0.f,6.283185f);
    // Keep clock and random offsets independent of the number and strength
    // of fires in a cluster. Smoke keeps rising as another tree catches.
    const double cycle=seconds/rng.uniform(42.f,65.f)+start;
    const float gust=float(std::fmod(seconds*.278,6.283185307179586))+start;
    const float far=glm::smoothstep(36.f,160.f,column.range);
    const float mass=column.weight*glm::smoothstep(0.f,.46f,s);
    for (int i=0; i<kPuffs; ++i) {
        const auto phase=rng.uniform(0.f,62.f);
        const double t=cycle+double(i)/kPuffs;
        const float age=float(t-std::floor(t));
        // Open the column from the ground up. A spent blast detaches
        // from the ground and continues rising while the soot dissipates.
        const float fraction=age*(.1f+.9f*age);
        const float front=glm::smoothstep(fraction,fraction+.072f,column.growth*1.072f);
        const float h=height*(fraction+column.lift);
        const float sway=.46f*std::sin(15.f*age-gust)+.3f*std::cos(24.f*age-2.f*gust);
        const float width=(1.03f+.86f*s+.177f*h)*rng.uniform(.82f,1.22f);
        const auto shift=downwind*(h*(.126f+.155f*age)+width*rng.uniform(-.24f,.24f))
                         +across*(width*(sway+rng.uniform(-.29f,.29f)));
        const auto at=column.origin+glm::dvec3(shift.x,.4f+h,shift.y);
        // Keep a narrow, antialiased core when a column is only a few
        // pixels wide. Leave the nearby foot to the existing smoke particles.
        const float pixelRadius=column.range*.00158f*glm::smoothstep(0.f,.25f,age);
        const float radius=std::sqrt(width*width+pixelRadius*pixelRadius);
        if (glm::distance(at,eye)<.9f*radius) continue;
        const float foot=glm::smoothstep(0.f,.106f,age)*glm::mix(glm::smoothstep(1.3f,7.f,h),1.f,far);
        const float fade=1.f-glm::smoothstep(.66f,1.f,age);
        const float shade=mass*front*foot*fade*(.58f+.18f*far);
        if (shade<.002f) continue;
        out.push_back({at,{},age,1.f,2.f*radius,0.f,shade,fx::Kind::Plume,phase});
    }
}

}

// Add long-range columns to a frame copy, leaving the particle simulation
// and its lifetime budget untouched. All coordinates remain world doubles.
inline void append(std::vector<fx::Particle>& out,std::span<const Source> sources,glm::dvec3 eye,double seconds) {
    if (sources.empty()) return;
    const auto columns=detail::columns(sources,eye);
    out.reserve(out.size()+columns.size()*kPuffs);
    for (const auto& column : columns) detail::emit(out,column,eye,seconds);
}

}
