#pragma once

#include "gen/placement.hpp"
#include "terrain.hpp"

namespace gen::carport {

constexpr float half=town::Precinct::laneWidth*.5f;
constexpr float sill=.025f;
constexpr float bay=6.6f;
constexpr float drop=3.12f;
constexpr float minimumLength=22.8f;

// Leave a strip of the parcel for vehicle access, shifting the facade
// only when its existing setback would put a column over the boundary.
inline void reserve(Placement& p,const town::Plot& plot) {
    const bool tower=p.type==BuildingType::HighRise;
    if ((!tower && p.type!=BuildingType::Office && p.type!=BuildingType::Loft) || p.stone!=StoneHouse::None ||
        p.fuel || p.rowFloors || plot.tight || p.cornerShop || p.outline.angular() ||
        plot.size.x<16.45 || plot.size.y<13.2) return;
    const auto span=float(plot.size.x*.5);
    const auto maxWidth=span*2.f-2.f*half-1.1f;
    // Towers derive height, setbacks and the lift core from their
    // narrower axis. Keep it unchanged when adding a covered lane.
    if (tower && p.footprint.size().x>maxWidth && maxWidth-.18f<p.footprint.size().y) return;
    if (p.footprint.size().y<bay+.76f) return;
    if (p.footprint.size().x>maxWidth) {
        const float delta=(p.footprint.size().x-maxWidth)*.5f+.09f;
        p.lot.min.x+=delta;
        p.lot.max.x-=delta;
        p.footprint=footprintOf(p.model());
    }
    const float shift=std::min(0.f,span-p.footprint.max.x-2.f*half-.42f);
    if (shift+p.footprint.min.x<.42f-span) return;
    p.centre+=shift*glm::vec2(p.forward.y,-p.forward.x);
    p.carport=Carport::Street;
}

inline void connect(Placement& p) {
    p.garage=true;
    auto& d=p.drive;
    d.front=p.forward;
    d.verge=p.walk.verge;
    d.start={p.footprint.max.x+half,p.footprint.max.y-.035f};
    d.gate={d.start.x,p.walk.gate.y};
    d.width=d.mouth=half-.18f;
    d.truck=true;
}

inline void fit(Placement& p,const terrain::Island& land,glm::dvec2 origin) {
    if (p.carport==Carport::None) return;
    p.carport=Carport::None;
    const auto right=glm::vec2(p.forward.y,-p.forward.x);
    const auto start=p.centre+right*(p.footprint.max.x+half)+p.forward*p.footprint.max.y;
    const float approach=p.walk.gate.y-p.footprint.max.y;
    // A shifted annex and an off-centre lobby can almost touch on a
    // narrow frontage. Keep the pedestrian paving clear of the lane.
    const auto limit=p.footprint.max.x+.06f;
    if (std::max(p.walk.start.x,p.walk.gate.x)+.98f>limit) return;
    const auto ground=[&](float x,float z) {
        return float(land.ground(origin+glm::dvec2(start+right*x-p.forward*z)));
    };
    if (approach<.65f || std::abs(p.base-ground(0,-approach))>.23f*approach+.17f) return;
    bool basement=p.footprint.size().y>=minimumLength && p.footing>4.f && p.base-p.footing<2.1f &&
                  rng::hash(p.seed,0x6A43)%3!=0;
    if (basement) {
        const auto centre=start-.5f*p.footprint.size().y*p.forward;
        const auto edge=glm::abs(right)*(half+.25f)+glm::abs(p.forward)*(.5f*p.footprint.size().y+.25f);
        basement=glm::all(glm::greaterThan(centre,edge)) &&
                 glm::all(glm::lessThan(centre+edge,glm::vec2(float(grid::kCellSize))));
    }
    float low=p.footing;
    for (float x:{-half+.22f,half-.22f}) {
        for (float z:{.05f,bay+.76f,basement ? p.footprint.size().y : 3.6f}) {
            const auto h=ground(x,z);
            if (h>p.base+.015f || h<1.85f || p.base-h>2.65f) return;
            low=std::min(low,h-.34f);
        }
    }
    p.walk.width=std::min(p.walk.width,limit-p.walk.start.x);
    p.walk.mouth=std::min(p.walk.mouth,limit-p.walk.gate.x);
    p.footing=low;
    p.carport=basement ? Carport::Underground : Carport::Street;
    connect(p);
}

}
