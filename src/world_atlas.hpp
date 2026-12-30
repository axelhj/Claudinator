#pragma once

#include "regions.hpp"
#include "terrain.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <vector>

namespace town::atlas {

// Keep the catalogue bearings and distances between centres. Magnify
// the local charts so even the smallest island group is selectable.
struct Projection {
    std::array<glm::dvec2,kRegionCount> centre{};
    double radius=0., font=0.;

    Projection(const RegionCatalogue& frames,glm::dvec2 screen) {
        glm::dvec2 lo=frames.front().origin,hi=lo;
        for (const auto& f:frames) {
            lo=glm::min(lo,f.origin);
            hi=glm::max(hi,f.origin);
        }
        const double edge=std::min(screen.x,screen.y);
        const auto scale=(screen-glm::dvec2(.26*edge,.44*screen.y))/(hi-lo);
        for (const auto& f:frames)
            centre[f.id]=screen*glm::dvec2(.5,.477)+(f.origin-(lo+hi)*.5)*std::min(scale.x,scale.y);
        radius=.096*edge;
        for (unsigned i=0;i<centre.size();++i)
            for (unsigned j=0;j<i;++j) {
                const auto d=glm::abs(centre[i]-centre[j]);
                radius=std::min(radius,glm::length(d)*.362);
            }
        font=std::min(radius*.27,glm::clamp(edge*.023,12.,24.));
    }

    std::optional<unsigned> hit(glm::dvec2 mouse) const {
        for (unsigned i=0;i<centre.size();++i) {
            const auto d=mouse-centre[i];
            if (glm::length(d)<=radius || (std::abs(d.x)<=radius && d.y>=radius && d.y<=radius+1.9*font)) return i;
        }
        return {};
    }
};

struct Trip {
    unsigned region;
    std::optional<glm::dvec2> point{};
};

// Regional survey before the full city, road and simulation data is
// loaded. Sample the same seeded shorelines as the local terrain, in
// local metres, never in the lower precision global rendering frame.
inline constexpr int pixels=256, columns=4, sheet=columns*pixels;
inline constexpr double insetHalf=253000.;
static_assert(2*kRegionCount<=columns*columns);
inline glm::ivec2 cell(unsigned id) { return {int(id)%columns,int(id)/columns}; }

inline std::vector<std::uint8_t> coastlines(const RegionCatalogue& frames) {
    std::vector<std::uint8_t> rgba(4*sheet*sheet);
    for (const auto& f:frames) {
        terrain::Island land(f.terrainSeed,f.coreBounds(),
                             f.population>=3000000 ? 48000. : terrain::kMainlandRadius,f.home());
        if (f.desert()) land.setDesert();
        if (f.home() || f.desert()) land.extendMainland();
        // An entire 128 km island chain becomes subpixel noise at icon
        // size. Use a central detail for the six archipelagos only.
        const auto paint=[&](unsigned slot,double half) {
            const auto origin=cell(slot)*pixels;
            const double pitch=2.*half/pixels;
            for (int y=0;y<pixels;++y) for (int x=0;x<pixels;++x) {
                const auto p=(glm::dvec2(x,y)+.5-pixels*.5)*pitch;
                if (glm::any(glm::greaterThan(glm::abs(p),f.bounds.half()))) continue;
                const double coast=land.shore(p);
                const auto at=4*((origin.y+y)*sheet+origin.x+x);
                glm::dvec3 color;
                if (coast<=0.) {
                    const double shelf=1.-glm::smoothstep(0.,2.8*pitch,-coast);
                    color=glm::mix(glm::dvec3(19,53,78),glm::dvec3(38,114,141),shelf);
                } else {
                    const double ridge=glm::smoothstep(80.,1600.,land.ground(p));
                    const auto plain=f.desert() ? glm::dvec3(219,161,93) : glm::dvec3(87,158,124);
                    const auto high=f.desert() ? glm::dvec3(139,80,54) : glm::dvec3(173,187,154);
                    color=glm::mix(glm::dvec3(233,214,158),glm::mix(plain,high,ridge),glm::smoothstep(0.,pitch*1.1,coast));
                }
                for (int k=0;k<3;++k) rgba[at+k]=std::uint8_t(color[k]);
                rgba[at+3]=255;
            }
        };
        paint(f.id,f.bounds.mapHalf());
        if (!f.home() && !f.desert()) paint(f.id+kRegionCount,insetHalf);
    }
    return rgba;
}
}
