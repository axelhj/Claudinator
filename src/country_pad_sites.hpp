#pragma once

#include "plan.hpp"
#include "rng.hpp"

namespace town {

// A forestry or rescue pad is a last connection for a remote settlement.
// Avoid adding one under an existing airport approach or beside an
// accessible regional road. A strip of level steps joins the road itself.
template<class Clear>
std::optional<CountryPad> ruralPad(const Plan& plan,glm::ivec2 cell,glm::dvec2 entry,const RoadView& local,Clear clear) {
    for (const auto& a:plan.airfields()) if (glm::distance(entry,a.centre)<10000.) return {};
    for (const auto& town:plan.towns()) if (glm::distance(entry,town.centre)<5500.) return {};
    const auto& net=plan.roads();
    for (std::size_t k=0;k<net.roads.size();++k) {
        if (!plan.roadHasAccess(k) || !net.near(k,entry,4700.)) continue;
        const auto& pts=net.roads[k].pts;
        for (std::size_t j=1;j<pts.size();++j)
            if (segmentDistance(entry,pts[j-1],pts[j])<4700.) return {};
    }
    const auto& land=plan.island();
    const double roadY=land.ground(entry)+.07;
    Rng rng(rng::hash(plan.seed(),0xCE1B,cell.x,cell.y));
    const auto base=rng.uniform(0.f,6.28f);
    const auto fits=[&](glm::dvec2 p,glm::dvec2 axis) {
        if (layoutAt(p+36.)!=cell || layoutAt(p-36.)!=cell || plan.waterReserved(p,34.) ||
            plan.nearRail(p,42.) || plan.trackDistance(p,50.)<50.) return false;
        for (const auto& ref:local.roads) {
            const auto& pts=ref.road->pts;
            for (std::size_t k=1;k<pts.size();++k) {
                const auto a=pts[k-1],b=pts[k];
                if (segmentDistance(p,a,b)<22. || segmentDistance(entry+axis*14.,a,b)<6. ||
                    segmentDistance(entry+axis*28.,a,b)<6.) return false;
            }
        }
        return clear(std::vector{entry,p});
    };
    for (int i=0;i<16;++i) {
        const double azimuth=base+i*2.39996323;
        const auto along=glm::dvec2(std::cos(azimuth),std::sin(azimuth));
        const auto side=glm::dvec2(-along.y,along.x);
        const auto p=entry+along*(i%2?48.:42.);
        if (!fits(p,along)) continue;
        double low=1.e6,high=-1.e6;
        for (int x=-2;x<=2;++x) for (int z=-2;z<=2;++z) {
            const auto q=p+side*(x*5.2)+along*(z*5.2);
            const auto h=land.ground(q);
            low=std::min(low,h);
            high=std::max(high,h);
        }
        if (high-low>1.5 || high<2. || std::abs(high-roadY)>2.4) continue;
        const double length=glm::distance(p,entry)-CountryPad::half;
        bool ramp=true;
        const double top=high+.13;
        for (double t=.15;t<1.;t+=.12)
            if (land.ground(entry+along*(t*length))>glm::mix(roadY,top,t)+.04) ramp=false;
        if (ramp) return CountryPad{entry,p,roadY,top,std::min(low,roadY)-.75};
    }
    return {};
}

}
