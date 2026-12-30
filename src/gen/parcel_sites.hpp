#pragma once

#include "gen/front_walk.hpp"
#include "gen/parcel_ground.hpp"
#include "gen/hillside.hpp"

namespace gen::parcel {

inline Placement address(const town::PlotRef& ref,glm::dvec2 origin,town::Profile shape) {
    const auto& plot=*ref.plot;
    Placement p;
    p.type=BuildingType::Loft;
    p.plot=ref.index;
    p.centre=glm::vec2(plot.centre-origin);
    p.forward=glm::vec2(plot.front);
    p.mediterranean=ref.hood->mediterranean || (plot.rowFloors && plot.rowFloors<=3);
    p.cornerShop=plot.cornerShop;
    p.rowFloors=plot.rowFloors;
    p.avenue=p.mediterranean && p.rowFloors>4;
    p.outline={shape,plot.outline.tilt};
    p.seed=rng::hash(plot.seed,0x51FC,int(shape),int(p.outline.tilt));
    const auto half=glm::vec2(plot.size*.5);
    p.lot={-half,half};
    return p;
}

// Both wings retain their parent lot and cell. The second looks out
// onto a small rear court reached by either side passage, so the two
// service fronts face each other across an uninterrupted back lane.
inline Placement wing(const town::PlotRef& ref,glm::dvec2 origin,bool street) {
    auto p=address(ref,origin,street ? town::Profile::StreetWing : town::Profile::RearWing);
    const float h=alleyWidth(p.outline)*.5f;
    const auto half=p.lot.max;
    const float taper=.088f+.057f*float(p.outline.tilt)/31.f;
    const float x=half.x*(street ? 1.f : 1.f-taper)-kSidePassage;
    if (street) p.lot={{-x,h+1.05f-.22f},{x,half.y}};
    else {
        p.lot={{-x,h-1.05f-.22f},{x,half.y-2.1f}};
        p.forward=-p.forward;
        p.rowFloors=p.rowFloors<=3 ? std::uint8_t(2+(p.seed%3==0)) :
                    std::uint8_t(std::clamp(int(p.rowFloors)+(p.seed%3 ? -1 : 1),4,p.mediterranean ? 7 : 8));
        p.avenue=p.mediterranean && p.rowFloors>4;
    }
    p.footprint=footprintOf(p.model());
    return p;
}

template<class Blocked>
void place(std::vector<Placement>& out,const town::Plan& plan,const town::PlotRef& ref,
           glm::dvec2 origin,const Blocked& blocked) {
    const auto& plot=*ref.plot;
    const float front=float(plot.size.y*.5);
    const auto fits=[&](Placement& p,float edge) {
        return !blocked(p) && fitPad(plan.island(),origin,p,edge);
    };
    if (plot.outline.shape==town::Profile::Court) {
        auto a=wing(ref,origin,true),b=wing(ref,origin,false);
        if (fits(a,front) && fits(b,front-1.45f)) {
            planWalk(a,plot,origin);
            auto back=plot;
            back.front=-back.front;
            back.size.y-=2.;
            planWalk(b,back,origin);
            b.walk.verge=0;
            out.push_back(a);
            out.push_back(b);
            return;
        }
        // Keep one coherent address if only the single continuous
        // foundation can be entered on a slope.
    }
    auto p=address(ref,origin,plot.outline.shape);
    p.footprint=footprintOf(p.model());
    if (!fits(p,front)) return;
    planWalk(p,plot,origin);
    out.push_back(p);
}

} // namespace gen::parcel
