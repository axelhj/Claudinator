#pragma once

#include "view_catalogue.hpp"
#include "plan.hpp"
#include "gen/forest.hpp"
#include "map_passes.hpp"

namespace views {

// Compare silhouettes against the underlying forest cover. Use a fixed
// lens and sample forest at world positions so a render setting cannot
// silently move the camera to a different hill.
inline View panorama(View v,const town::Plan& plan) {
    using Point=glm::dvec2;
    const auto& land=plan.island();
    const auto point=[&](Point p,double h) {
        return glm::vec3(float(p.x),float(h-land.ground(p)),float(p.y));
    };
    const std::string_view name=v.name;
    if (name=="summit-run" || name=="summit-road") {
        town::MapPasses passes(plan);
        const auto* pass=passes.cycle(plan.startCentre(),true);
        if (!pass) return v;
        const auto& p=plan.roads().roads[pass->road].pts;
        std::size_t best=p.size()/2;
        double rating=-1.;
        for (std::size_t i=6;i+6<p.size();++i) {
            const double score=land.ground(p[i])+2.*town::segmentDistance(p[i],p[i-6],p[i+6]);
            if (score>rating) { rating=score; best=i; }
        }
        const auto c=p[best];
        const auto along=glm::normalize(p[best+1]-p[best-1]);
        auto down=Point(-along.y,along.x);
        if (land.ground(c+down*140.)>land.ground(c-down*140.)) down=-down;
        const auto h=land.ground(c);
        if (name=="summit-run") {
            const auto eye=c+down*260.-along*181.;
            v.pos=point(eye,std::max(h+126.,land.ground(eye)+52.));
            v.target=point(c,h+6.);
        } else {
            const auto eye=c+down*1.6;
            const auto target=p[std::min(p.size()-1,best+2)];
            v.pos=point(eye,h+2.55);
            v.target=point(target,land.ground(target)+2.7);
        }
        return v;
    }
    const auto centre=plan.startCentre();
    auto target=centre;
    double best=-1.e8;
    for (int j=-18;j<=18;++j) for (int i=-18;i<=18;++i) {
        const auto q=centre+Point(i,j)*2700.;
        if (land.shore(q)<1100.) continue;
        const double h=land.ground(q);
        if (h<27. || h>560.) continue;
        double trees=0.,min=h,max=h;
        for (int z=-1;z<=1;++z) for (int x=-1;x<=1;++x) {
            const auto at=q+Point(x,z)*238.;
            trees+=gen::canopyCoverage(plan,at);
            const auto local=land.ground(at);
            min=std::min(min,local);
            max=std::max(max,local);
        }
        const double score=trees+.024*std::min(160.,max-min)+.001*h;
        if (score>best) { target=q; best=score; }
    }
    const bool wide=name=="treeline-horizon";
    const bool band=name=="treeline-belt";
    const auto distance=wide ? 31500. : band ? 11600. : 5850.;
    const auto height=wide ? 7190. : band ? 1680. : 495.;
    const auto eye=target+Point(-.8,.6)*distance;
    v.pos=point(eye,std::max(land.ground(target)+height,land.ground(eye)+250.));
    v.target=point(target,land.ground(target)+11.);
    return v;
}

}
