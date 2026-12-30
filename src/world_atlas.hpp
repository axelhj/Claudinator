#pragma once

#include "regions.hpp"
#include "terrain.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <vector>

namespace town::atlas {

// A single, continuous metric projection. Adjacent chart edges and
// player coordinates use the same scale even on narrow displays.
struct Projection {
    std::array<glm::dvec2,kRegionCount> centre{};
    double radius=0., font=0.;

    Projection(const RegionCatalogue& frames,glm::dvec2 screen) {
        radius=std::min(.118*screen.x,.188*screen.y);
        const auto middle=(frames.front().origin+frames.back().origin)*.5;
        for (const auto& f:frames)
            centre[f.id]=screen*glm::dvec2(.5,.485)+(f.origin-middle)*(2.*radius/kChartSpan);
        font=std::min(radius*.16,glm::clamp(screen.y*.023,12.,24.));
    }

    std::optional<unsigned> hit(glm::dvec2 mouse) const {
        for (unsigned i=0;i<centre.size();++i) {
            const auto d=mouse-centre[i];
            if (d.x>=-radius && d.x<radius && d.y>=-radius && d.y<radius) return i;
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
static_assert(kRegionCount<=columns*columns);
inline glm::ivec2 cell(unsigned id) { return {int(id)%columns,int(id)/columns}; }

inline std::vector<std::uint8_t> coastlines(const RegionCatalogue& frames) {
    std::vector<std::uint8_t> rgba(4*sheet*sheet);
    for (const auto& f:frames) {
        terrain::Island land(f.terrainSeed,f.coreBounds(),
                             f.population>=3000000 ? 48000. : terrain::kMainlandRadius,f.home());
        if (f.planetary) land.setPlanet();
        if (f.desert()) land.setDesert();
        if (f.planetary || f.home() || f.desert()) land.extendMainland();
        const auto origin=cell(f.id)*pixels;
        const double pitch=2.*f.bounds.mapHalf()/pixels;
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
    }
    return rgba;
}
}
