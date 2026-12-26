#pragma once
#include "parking_sites.hpp"
#include "plan.hpp"
#include "roads.hpp"

namespace town {



struct StreetSetback {
    std::vector<const Road*> highways;
    StreetSetback(const RoadNet& net, glm::dvec2 centre, double reach) {
        for (std::size_t i=0; i<net.roads.size(); ++i)
            if (net.roads[i].kind==RoadKind::Highway && net.near(i,centre,reach))
                highways.push_back(&net.roads[i]);
    }
    void trim(Road& street, const MetroPark* park = nullptr) const {
        if (highways.empty() && !park) return;
        auto& pts=street.pts;
        std::size_t start=0, first=0, end=0;
        double run=0, longest=0;
        for (std::size_t i=1; i<pts.size(); ++i) {
            const auto segment=pts[i]-pts[i-1];
            const double length=glm::length(segment);
            const auto mid=(pts[i]+pts[i-1])*.5;
            const double setback=street.halfCorridor()+9.;
            const glm::dvec2 half(setback, length*.5+setback);
            bool clear = !park || segmentDistance(park->centre, pts[i-1], pts[i]) > std::min(park->radius.y * .64, 112.);
            for (const auto* highway : highways)
                if (!footprintClearOfRoad(mid,segment/length,half,*highway)) { clear=false; break; }
            if (!clear) { start=i; run=0; continue; }
            run+=length;
            if (run>longest) { first=start; end=i; longest=run; }
        }
        if (end+1==pts.size() && first==0) return;
        pts.resize(end+1);
        pts.erase(pts.begin(),pts.begin()+std::ptrdiff_t(first));
        street.deadEnd=false;
    }
};
}
