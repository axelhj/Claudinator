#pragma once

#include "roads.hpp"
#include <algorithm>
#include <cmath>

namespace town::interchange {
using Point = glm::dvec2;
inline Point right(Point d) { return {-d.y,d.x}; }

struct Path {
    const Road& r;
    std::vector<double> arc;
    explicit Path(const Road& road) : r(road), arc(r.pts.size()) {
        for (std::size_t i=1;i<arc.size();++i)
            arc[i]=arc[i-1]+glm::distance(r.pts[i-1],r.pts[i]);
    }
    Point at(double s) const {
        if (s<=0) return r.pts.front();
        if (s>=arc.back()) return r.pts.back();
        const auto i=std::size_t(std::upper_bound(arc.begin(),arc.end(),s)-arc.begin());
        return glm::mix(r.pts[i-1],r.pts[i],(s-arc[i-1])/(arc[i]-arc[i-1]));
    }
    Point dir(double s) const { return glm::normalize(at(s+5.)-at(s-5.)); }
};

// Keep the actual attachment points. Proximity to the crossing alone cannot
// distinguish the two ends of a ramp at an oblique intersection.
struct Ramps {
    std::vector<Road> roads;
    std::vector<Point> upper, lower;
    Road& add(const Path& h, const Path& street, Point start, Point finish) {
        upper.push_back(start);
        lower.push_back(finish);
        Road& r=roads.emplace_back();
        r.kind=RoadKind::Collector;
        r.width=5.4;
        r.town=h.r.town;
        r.slip=true;
        r.continental=h.r.continental || street.r.continental;
        r.pts.push_back(start);
        return r;
    }
};

inline void curve(Road& ramp, Point c, Point e, Point finish, int count) {
    const auto start=ramp.pts.back();
    for (int k=1;k<=count;++k) {
        const double a=double(k)/count, z=1.-a;
        ramp.pts.push_back(start*(z*z*z)+c*(3.*z*z*a)+e*(3.*z*a*a)+finish*(a*a*a));
    }
}

// One approach at each end of the underpass, with both motorway directions
// connected. A terminal feeder continues only as far as the opposite pair.
inline Ramps diamond(const Path& h, const Path& street, double s, double t,
                     double before, double after, double offset) {
    const auto axis=h.dir(s), u=street.dir(t);
    const double sine=std::abs(glm::dot(right(axis),u));
    if (sine<.28 || street.r.sidewalk>0 || street.r.width<6.) return {};
    const double reach=offset/sine;
    if ((t>0 && t<reach+16.) || (t<street.arc.back() && t+reach+16.>street.arc.back())) return {};
    Ramps result;
    for (double end : {-1.,1.}) for (double side : {-1.,1.}) {
        const double a=s+end*(end<0 ? before : after), b=t+side*reach;
        const bool extend=b<0. || b>street.arc.back();
        const Point start=h.at(a), finish=extend ? street.at(t)+u*(side*reach) : street.at(b);
        const auto along=-end*h.dir(a), across=side*(extend ? u : street.dir(b));
        if (glm::dot(along,-end*axis)<.78 || glm::dot(across,side*u)<.78) return {};
        // Keep a straight approach on both sides of each ramp terminal.
        // On a bend the compact layout gets a second try closer to the deck.
        if (!extend && glm::dot(street.dir(b-18.),street.dir(b+18.))<.94) return {};
        const double run=glm::dot(finish-start,along);
        if (run<64.) return {};
        const double turn=glm::dot(right(axis),across)>0 ? 1. : -1.;
        const Point outward=right(h.dir(a))*turn;
        if (glm::dot(finish-start,outward)<24.) return {};
        const double taper=std::min(80.,run*.36);
        const Point c=start+along*taper+outward*(taper*.42);
        const Point e=finish+right(across)*(turn*-end*std::min(58.,run*.25));
        auto& ramp=result.add(h,street,start,finish);
        curve(ramp,c,e,finish,32);
        if (turn*end>0.) std::reverse(ramp.pts.begin(),ramp.pts.end());
    }
    return result;
}

// Each quadrant has a sweeping right turn outside a returning left-turn
// loop. The inner mouths sit beyond the raised approach on the high road.
// Orient each pair independently so both roads always merge on the right.
inline Ramps cloverleaf(const Path& h, const Path& low, double s, double t, double inner) {
    if (std::min(t,low.arc.back()-t)<344. || std::abs(glm::dot(h.dir(s),low.dir(t)))>.65) return {};
    Ramps out;
    for (double a : {-1.,1.}) for (double b : {-1.,1.}) {
        const Point x=a*h.dir(s), z=b*low.dir(t);
        const bool reverse=glm::dot(right(x),z)<0;
        const auto bend=[&](bool loop) {
            const double i=s+a*(loop?inner:415.), j=t+b*(loop?74.:320.);
            const auto start=h.at(i), finish=low.at(j);
            const auto u=a*h.dir(i), v=b*low.dir(j);
            if (glm::dot(u,x)<.97 || glm::dot(v,z)<.97) return false;
            auto& ramp=out.add(h,low,start,finish);
            const auto mid=h.at(s)+(loop?inner-31.:inner+13.)*x+z*(loop?104.:171.);
            if (loop) {
                curve(ramp,start+u*71.+z*25.,mid+x*89.,mid,24);
                curve(ramp,mid-x*81.,finish+v*63.+x*28.,finish,22);
            } else {
                curve(ramp,start-u*68.+z*29.,mid+x*102.-z*29.,mid,28);
                curve(ramp,mid-x*102.+z*29.,finish-v*74.+x*32.,finish,28);
            }
            if (reverse==loop) std::reverse(ramp.pts.begin(),ramp.pts.end());
            return true;
        };
        if (!bend(true) || !bend(false)) return {};
    }
    return out;
}
} // namespace town::interchange
