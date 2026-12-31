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
    if (name=="treeline-shelf" || name=="treeline-slope" || name=="treeline-air") {
        // Survey the same shelf for all three shots, independently of
        // density, canopy and the selected level of detail.
        Point site=plan.startCentre(), up(1.,0.);
        double best=-1.e8;
        const auto search=[&](Point centre,double pitch) {
            for (int j=-32;j<=32;++j) for (int i=-32;i<=32;++i) {
                const auto p=centre+Point(i,j)*pitch;
                const double h=land.ground(p);
                if (h<200. || h>1130.) continue;
                const auto dx=Point(6.,0.),dz=Point(0.,6.);
                const Point slope(land.ground(p+dx)-land.ground(p-dx),land.ground(p+dz)-land.ground(p-dz));
                const double rise=glm::length(slope);
                if (rise<.6 || rise>5.4) continue;
                const auto along=slope/rise;
                const double grade=(land.ground(p+along*45.)-land.ground(p-along*45.))/90.;
                const double score=-std::abs(h-890.)/130.-std::abs(rise-2.44)-5.*std::abs(grade-.21);
                if (score>best) best=score,site=p,up=along;
            }
        };
        search(site,3600.);
        if (best<-1. && land.massif().placed) search(land.massif().summit,115.);
        search(site,18.);
        const auto side=Point(-up.y,up.x);
        const bool air=name=="treeline-air", close=name=="treeline-shelf";
        const double range=air ? 4300. : close ? 12. : 195.;
        const auto eye=site+(.75*side-.66*up)*range;
        const double h=land.ground(site), rise=air ? 2300. : close ? 3.75 : 72.;
        v.pos=point(eye,std::max(h+rise,land.ground(eye)+.66*rise));
        v.target=point(site,h+(close ? .7 : 6.));
        return v;
    }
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
    // The overlap view keeps its subject between the two draw-distance
    // presets. Full distance shows the planted stand and short distance
    // shows the strips at the same camera pose.
    const bool overlap=name=="treeline-overlap";
    const auto distance=wide ? 31500. : band ? 11600. : overlap ? 2730. : 5850.;
    const auto height=wide ? 7190. : band ? 1680. : overlap ? 930. : 495.;
    const auto eye=target+Point(-.8,.6)*distance;
    v.pos=point(eye,std::max(land.ground(target)+height,land.ground(eye)+250.));
    v.target=point(target,land.ground(target)+11.);
    return v;
}

}
