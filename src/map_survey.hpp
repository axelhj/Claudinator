#pragma once

#include "world_atlas.hpp"
#include "map_relief.hpp"
#include "province_survey.hpp"

#include <algorithm>
#include <compare>
#include <map>

namespace town::atlas {

// A neighbouring province is often already in the current 3x3 plan.
// Rendering can reuse it while travel still changes the active province.
inline bool coversView(const RegionFrame& frame,const Passage& focus,glm::dvec2 half) {
    if (frame.id!=focus.region) return false;
    if (!frame.streaming) return true;
    return glm::all(glm::greaterThan(focus.local-half,province::lower(frame))) &&
           glm::all(glm::lessThan(focus.local+half,province::upper(frame)));
}

// The 160 texel grid divides a chart exactly at every zoom, including
// the two cells either side of an ocean boundary. Positions are always
// in the unwrapped space of the active view, never float world metres.
struct SurveyCell {
    static constexpr int side=160,border=2,width=side+2*border,last=16;
    int level=0,x=0,y=0;
    auto operator<=>(const SurveyCell&) const = default;
    static constexpr double pitch(int n) { return double(1u<<n); }
    static constexpr double span(int n) { return side*pitch(n); }
    double size() const { return span(level); }
    glm::dvec2 corner() const { return glm::dvec2(x,y)*size(); }
    glm::dvec2 centre() const { return corner()+size()*.5; }
    glm::dvec2 uv(glm::dvec2 p) const {
        return ((p-corner())/pitch(level)+double(border))/double(width);
    }
    static SurveyCell at(glm::dvec2 p,int n) {
        const auto key=glm::ivec2(glm::floor(p/span(n)));
        return {n,key.x,key.y};
    }

    std::vector<std::uint8_t> sample(const RegionFrame& here) const {
        const auto location=locate(here,centre());
        auto frame=planet(here.worldSeed)[location.region];
        frame.streaming=here.streaming;
        // The same relief, contours and elevation bands as the street map.
        // Two additional texels provide centred differences and a bilinear
        // halo all the way to each edge, independent of task order.
        const auto land=surveyLand(frame);
        return mapRelief(land,width,width*pitch(level)*.5,location.local);
    }
};
static_assert(2.*SurveyCell::span(SurveyCell::last)==kChartSpan);

struct SurveyGrid {
    using Point=glm::dvec2;
    static constexpr int budget=96;
    SurveyCell first,last;
    bool enabled=false;
    double opacity=0.;
    Point centre{};
    struct Patch { SurveyCell cell, image; };
    std::vector<Patch> visible;
    std::vector<SurveyCell> missing;
    bool ready=true;

    SurveyGrid(const Camera& view,Point size):centre(view.centre) {
        const auto half=.5*size*view.mpp;
        const double extent=std::max(half.x,half.y)*2./kChartSpan;
        // Fade to the overview only near the extent of an entire continent.
        opacity=1.-glm::smoothstep(.80,.98,extent);
        enabled=opacity>0.;
        if (!enabled) return;
        for (int n=0;n<=SurveyCell::last;++n) {
            if (SurveyCell::pitch(n)<view.mpp*.74 && n!=SurveyCell::last) continue;
            first=SurveyCell::at(centre-half,n);
            last=SurveyCell::at(centre+half,n);
            if ((last.x-first.x+1)*(last.y-first.y+1)<=budget) break;
        }
    }

    // Prioritise a continuous preview first, then its intermediate level,
    // then the final cells. Reuse any available parent immediately. A pan
    // replaces the request list without cancelling work on other threads.
    template<class Cached>
    void prepare(Cached cached) {
        ready=true;
        visible.clear();
        missing.clear();
        if (!enabled) return;
        const int level=first.level;
        std::map<SurveyCell,double> wanted;
        for (int y=first.y;y<=last.y;++y) for (int x=first.x;x<=last.x;++x) {
            const SurveyCell cell{level,x,y};
            int n=level;
            for (;n<=SurveyCell::last;++n) {
                const auto key=SurveyCell::at(cell.centre(),n);
                if (!cached(key)) continue;
                visible.push_back({cell,key});
                break;
            }
            if (n==level) continue;
            ready=false;
            for (int i=level;i<n && i<=level+2;++i) {
                const auto key=SurveyCell::at(cell.centre(),i);
                wanted.try_emplace(key,glm::distance(key.centre(),centre));
            }
        }
        for (auto [key,distance]:wanted) missing.push_back(key);
        std::stable_sort(missing.begin(),missing.end(),[&](auto a,auto b) {
            if (a.level!=b.level) return a.level>b.level;
            return wanted.at(a)<wanted.at(b);
        });
    }
};

}
