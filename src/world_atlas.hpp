#pragma once

#include "regions.hpp"
#include "terrain.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <vector>

namespace town::atlas {

inline constexpr double sheetTop=.04,sheetBottom=.888;
inline constexpr double sheetCentre=(sheetTop+sheetBottom)*.5;

inline double chartWidth(glm::dvec2 size) {
    return std::min(.944*size.x,(sheetBottom-sheetTop)*size.y)/kChartSide;
}
inline bool onSheet(glm::dvec2 global) {
    const auto index=glm::floor(global/kChartSpan+.5);
    return glm::all(glm::greaterThanEqual(index,glm::dvec2(0))) &&
           glm::all(glm::lessThan(index,glm::dvec2(kChartSide)));
}

struct Projection {
    std::array<glm::dvec2,kRegionCount> centre{};
    double radius=0., font=0.;

    Projection(const RegionCatalogue& frames,glm::dvec2 screen) {
        radius=.5*chartWidth(screen);
        const auto middle=(frames.front().origin+frames.back().origin)*.5;
        for (const auto& f:frames)
            centre[f.id]=screen*glm::dvec2(.5,sheetCentre)+(f.origin-middle)*(2.*radius/kChartSpan);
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

struct Camera {
    using Point=glm::dvec2;
    Point centre{};
    double mpp=0.;
    Point at(Point offset) const { return centre+offset*mpp; }
    Point screen(Point local) const { return (local-centre)/mpp; }
    double limit(Point size) const {
        return kChartSpan/chartWidth(size);
    }
    bool full(Point size) const { return mpp>=limit(size)*.99999; }
    void fit(const RegionFrame& frame,Point size) {
        mpp=limit(size);
        centre=Point(.5*(kChartSide-1))*kChartSpan-frame.origin+Point(0.,size.y*(.5-sheetCentre)*mpp);
    }
    void zoom(const RegionFrame& frame,Point size,Point cursor,double wheel) {
        if (wheel==0.) return;
        const double next=std::max(.4,mpp*std::pow(.8,wheel));
        if (next>=limit(size)) { fit(frame,size); return; }
        centre+=cursor*(mpp-next);
        mpp=next;
    }
    std::optional<Passage> pick(const RegionFrame& frame,Point size,Point cursor) const {
        const auto p=at(cursor);
        if (full(size) && !onSheet(p+frame.origin)) return {};
        return locate(frame,p);
    }

    // Return the local centre only if the detailed map can cover the
    // complete viewport. At an ocean seam both coastlines stay visible.
    std::optional<Passage> detail(const RegionFrame& frame,Point size) const {
        if (mpp>1550.) return {};
        const auto p=locate(frame,centre);
        if (glm::any(glm::greaterThan(glm::abs(p.local)+size*(.5*mpp),Point(kChartSpan*.5)))) return {};
        return p;
    }
};

// Regional survey before the full city, road and simulation data is
// loaded. Sample the same seeded shorelines as the local terrain, in
// local metres, never in the lower precision global rendering frame.
inline constexpr int pixels=256, columns=kChartSide, sheet=columns*pixels;
static_assert(kRegionCount<=columns*columns);
inline glm::ivec2 cell(unsigned id) { return chartIndex(id); }

inline terrain::Island surveyLand(const RegionFrame& f) {
    terrain::Island land(f.terrainSeed,f.coreBounds(),
                         f.population>=3000000 ? 48000. : terrain::kMainlandRadius,f.home());
    if (f.streaming) land.setRegional();
    else if (f.planetary) land.setPlanet();
    if (f.desert()) land.setDesert();
    if (f.jungle()) land.setJungle();
    if (f.planetary || f.home() || f.desert()) land.extendMainland();
    return land;
}

// A streamed overview has no roads, lakes, pads or plaza. The small
// shore terraces end below 50 m, below the first 80 m shading band.
// Read the shoreline and elevation in one terrain evaluation.
inline terrain::Sample overviewPoint(const terrain::Island& land,glm::dvec2 p) {
    if (land.regional()) return land.sample(p);
    terrain::Sample point;
    point.shore=land.shore(p);
    if (point.shore>0.) point.height=land.ground(p);
    return point;
}

// A partial survey needs only the cells under the cursor. In particular
// zooming across a coast never builds a road network or instantiates a game.
inline void paint(std::vector<std::uint8_t>& rgba,int stride,glm::ivec2 origin,int side,
                  const RegionFrame& f,glm::dvec2 centre,double pitch) {
    const auto land=surveyLand(f);
    for (int y=0;y<side;++y) for (int x=0;x<side;++x) {
        const auto p=centre+(glm::dvec2(x,y)+.5-side*.5)*pitch;
        if (glm::any(glm::greaterThan(glm::abs(p),f.bounds.half()))) continue;
        const auto point=overviewPoint(land,p);
        const double coast=point.shore;
        const auto at=4*((origin.y+y)*stride+origin.x+x);
        glm::dvec3 color;
        if (coast<=0.) {
            const double shelf=1.-glm::smoothstep(0.,2.8*pitch,-coast);
            color=glm::mix(glm::dvec3(19,53,78),glm::dvec3(38,114,141),shelf);
        } else {
            const double ridge=glm::smoothstep(80.,1600.,point.height);
            const auto plain=f.desert() ? glm::dvec3(219,161,93) :
                             f.jungle() ? glm::dvec3(38,128,79) : glm::dvec3(87,158,124);
            const auto high=f.desert() ? glm::dvec3(139,80,54) :
                            f.jungle() ? glm::dvec3(145,179,111) : glm::dvec3(173,187,154);
            color=glm::mix(glm::dvec3(233,214,158),glm::mix(plain,high,ridge),glm::smoothstep(0.,pitch*1.1,coast));
        }
        for (int k=0;k<3;++k) rgba[at+k]=std::uint8_t(color[k]);
        rgba[at+3]=255;
    }
}

inline std::vector<std::uint8_t> coastlines(const RegionCatalogue& frames) {
    std::vector<std::uint8_t> rgba(4*sheet*sheet);
    for (const auto& f:frames)
        paint(rgba,sheet,cell(f.id)*pixels,pixels,f,glm::dvec2(0),2.*f.bounds.mapHalf()/pixels);
    return rgba;
}
}
