#pragma once

#include "ridge_alignment.hpp"
#include "ridge_profile.hpp"

namespace town::mountain::ridge {

// Allow for the deck ramps, actual pavement samples, and the interpolation
// at a terrain cell edge. Do not count tiny breaks between adjacent spans
// as landings. The road needs a real stretch of rock under both shoulders.
inline std::vector<Point> longSpans(const std::vector<Viaduct>& decks) {
    std::vector<Point> result;
    Point span{0.,0.};
    for (const auto& deck:decks) {
        if (deck.s0-span.y>18.) {
            if (span.y-span.x>460.) result.push_back(span);
            span.x=deck.s0;
        }
        span.y=deck.s1;
    }
    if (span.y-span.x>460.) result.push_back(span);
    return result;
}

// Vertical alignment cannot solve every ravine. Find the nearest flank
// above the minimum feasible height, then ease the route sideways into
// that face and survey again. Keep the final junction approaches fixed.
inline std::vector<Point> embed(const terrain::Island& land,const std::vector<Point>& line,
                                const Grade& grade,const std::vector<Point>& gaps) {
    const auto& arc=grade.arc;
    std::vector<Traverse> path;
    path.reserve(line.size());
    for (auto p:line) path.push_back({p,0.});
    for (const auto span:gaps) {
        const double middle=.5*(span.x+span.y);
        double best=1.e12,at=0.,reach=0.;
        Point shift(0.);
        for (auto i=std::size_t(2);i+2<line.size();i+=3) {
            if (arc[i]<span.x+95. || arc[i]>span.y-95.) continue;
            const auto need=grade.minimum[std::size_t(arc[i]/kGradeStep)]+4.;
            const auto dir=glm::normalize(line[i+2]-line[i-2]);
            const Point normal(-dir.y,dir.x);
            for (double d:{8.,16.,26.,38.,52.,68.,84.}) {
                const double spread=std::max(132.,32.+3.1*d);
                if (std::min(arc[i],arc.back()-arc[i])<spread+24.) continue;
                const double base=d+.17*std::abs(arc[i]-middle);
                if (base>=best) break;
                for (double sign:{-1.,1.}) {
                    const auto move=normal*(d*sign);
                    const double h=land.ground(line[i]+move);
                    if (h<need) continue;
                    const double cost=base+.25*std::max(0.,h-need-6.);
                    if (cost>=best) continue;
                    best=cost; shift=move; at=arc[i]; reach=spread;
                }
            }
        }
        if (!reach) return {};
        for (std::size_t i=1;i+1<path.size();++i) {
            const double distance=std::abs(arc[i]-at);
            if (distance<reach) path[i].p+=shift*(1.-glm::smoothstep(.10,1.,distance/reach));
        }
    }
    return roadway(path);
}

}
