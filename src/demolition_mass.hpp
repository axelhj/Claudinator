#pragma once

#include "fire.hpp"
#include "gen/blast_openings.hpp"
#include "gen/parcel_damage.hpp"

namespace fire::debris {

// Gameplay estimates in metric tonnes and metres. Use the actual hole in
// a fallen deck, not the perimeter where its handful of flying pieces spawn.
inline constexpr float concrete=2.4f;
inline constexpr float facade=.18f*concrete;

inline float newWall(const Building::Level& level,const std::vector<Breach>& cuts,std::size_t index,
                     town::Outline outline={}) {
    const auto& hit=cuts[index];
    if (hit.glassOnly || hit.radius<=0.f) return 0.f;
    // Union the same intervals the facade and street rubble use. Subtract
    // earlier openings, including cuts whose debris is still in the air.
    std::vector<gen::blast::Opening> walls;
    const auto add=[&](const Breach& cut) {
        if (cut.glassOnly || cut.bottom!=hit.bottom || cut.top!=hit.top) return;
        gen::blast::exposures(walls,level.bounds,level.base,level.top,cut,outline);
    };
    const auto total=[&] {
        float area=0.f;
        for (const auto& w:walls) area+=w.height*(w.hi-w.lo);
        return area;
    };
    for (std::size_t i=0;i<index;++i) add(cuts[i]);
    const float prior=total();
    add(hit);
    return std::max(0.f,total()-prior)*facade;
}

inline float deck(const Building::Level& level,const std::vector<Breach>& cuts,std::size_t index,
                     town::Outline outline={}) {
    const auto& hit=cuts[index];
    if (!hit.heavy || hit.glassOnly || level.base<=0.f) return 0.f;
    int hits=0;
    for (std::size_t i=0;i<=index;++i)
        if (cuts[i].heavy && !cuts[i].glassOnly && cuts[i].bottom==hit.bottom) ++hits;
    if (hits!=kSlabFailureHits) return 0.f;
    return gen::parcel::deckArea(level.bounds,outline,gen::blast::rim)*gen::blast::slabDepth*concrete;
}

inline bool timberShell(const gen::Placement& p) {
    using T=gen::BuildingType;
    // Inspect the same seeded walls that the renderer uses. A brick
    // villa and a clapboard one can have exactly the same footprint.
    switch (p.type) {
        case T::Victorian: return p.model().victorian.facade.wall.material==Material::Clapboard;
        case T::Villa: return p.model().villa.facade.wall.material==Material::Clapboard;
        case T::Barn: case T::Shed: return true;
        default: return false;
    }
}

// Cumulative mass for a small structure. The ground slab stays on the
// ground. Upper storeys and half of the masonry fall at the shell stage,
// the remaining walls on the final strike. A roof alone is much lighter.
inline float fallen(const Building& b,Stage stage) {
    if (stage<Stage::Collapsed || b.levels.empty()) return 0.f;
    const auto& levels=b.levels;
    const int floors=std::max(1,b.view.floors);
    const auto& top=levels[std::min<std::size_t>(floors,levels.size())-1];
    const auto roof=top.bounds.size();
    float tonnes=(b.timber ? .028f : .048f)*roof.x*roof.y;
    if (stage==Stage::Collapsed) return tonnes;
    for (int i=0;i<floors;++i) {
        const auto& f=levels[std::min<std::size_t>(i,levels.size()-1)];
        const auto size=f.bounds.size();
        const float walls=2.f*(size.x+size.y)*(f.top-f.base);
        const float fraction=stage==Stage::Shell && i==0 ? .50f : .91f;
        tonnes+=walls*fraction*(b.timber ? .044f : b.view.industrial ? .028f : .218f);
        if (i) tonnes+=(b.timber ? .054f : .155f)*size.x*size.y;
    }
    return tonnes;
}
}
