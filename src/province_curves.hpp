#pragma once

#include "province.hpp"
#include "rng.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <vector>

namespace town::province {

enum class Alignment { Original, Straight, Sweeping, Winding, Hairpin };

// Classify a whole connection, never a mesh segment or a streaming cell.
inline Alignment alignment(std::uint64_t seed,bool motorway) {
    const auto pick=rng::hash(seed,0x119B)%100;
    if (pick<30) return Alignment::Original;
    if (pick<39) return Alignment::Straight;
    if (!motorway && pick>=96) return Alignment::Hairpin;
    return pick<66 ? Alignment::Sweeping : Alignment::Winding;
}

// Reserve exactly three existing alignments per ten completed long
// connections. A rejected route never spends one of those places.
struct AlignmentSeries {
    int remaining=10,originals=3;
    Alignment next(std::uint64_t seed,bool fast) const {
        const auto choice=alignment(seed,fast);
        if (remaining==originals) return Alignment::Original;
        if (!originals && choice==Alignment::Original)
            return seed%2 ? Alignment::Sweeping : Alignment::Winding;
        return choice;
    }
    void accept(Alignment choice) {
        if (choice==Alignment::Original) --originals;
        if (!--remaining) *this={};
    }
};

// Three chains of tangent-continuous arcs, each with its own sequence
// of lengths and offsets. Successive bends can turn the same way, fade
// into a straight or tighten in groups without a repeating wavelength.
class Course {
    struct Knot { double s,y=0.,slope=0.; };
    using Chain=std::vector<Knot>;
    std::array<Chain,3> arcs_;
    double length_,strength_;

    void build(std::uint64_t seed,int band,double span,double ratio) {
        Rng r(rng::hash(seed,0x120C,band));
        auto& knots=arcs_[band];
        span=std::min(span,.4*length_);
        knots.reserve(std::size_t(length_/span)+4);
        knots.push_back({0.});
        double s=0.;
        while (length_-s>span*1.35) {
            const double step=std::min(span*r.uniform(.48f,1.56f),length_-s-.55*span);
            s+=step;
            knots.push_back({s});
        }
        knots.push_back({length_});
        for (std::size_t i=1;i+1<knots.size();++i) {
            auto& p=knots[i];
            const double room=std::min(p.s-knots[i-1].s,knots[i+1].s-p.s);
            p.y=ratio*room*r.uniform(-1.f,1.f);
        }
        // Limit the tangent by both neighbours. Local extrema and the
        // surveyed approach at either end have a horizontal tangent.
        for (std::size_t i=1;i+1<knots.size();++i) {
            const auto& a=knots[i-1];
            auto& p=knots[i];
            const auto& b=knots[i+1];
            const double u=(p.y-a.y)/(p.s-a.s),v=(b.y-p.y)/(b.s-p.s);
            if (u*v>0.) p.slope=2.*u*v/(u+v);
        }
    }

    static double offset(const Chain& chain,double s) {
        if (chain.empty()) return 0.;
        const auto next=std::lower_bound(chain.begin()+1,chain.end(),s,
            [](const Knot& p,double at){return p.s<at;});
        const auto& a=next[-1];
        const auto& b=*next;
        const double ds=b.s-a.s,t=(s-a.s)/ds,u=1.-t;
        return glm::mix(a.y,b.y,t*t*(3.-2.*t))+ds*t*u*(a.slope*u-b.slope*t);
    }

public:
    Course(std::uint64_t seed,Alignment style,bool fast,double length,double strength,double mpp=0.)
        : length_(length),strength_(strength) {
        if (style==Alignment::Straight || style==Alignment::Original || length<1.) strength_=0.;
        if (!strength_) return;
        const double scale=style==Alignment::Sweeping ? .68 : 1.;
        build(seed,0,fast ? 14600. : 7600.,scale*(fast ? .188 : .258));
        if (mpp<560.) build(seed,1,fast ? 2460. : 920.,scale*(fast ? .145 : .21));
        // Fine changes of bearing are visible on local charts and at
        // driving distance. Avoid constructing these on continental maps.
        if (mpp<92.) build(seed,2,fast ? 515. : 212.,scale*scale*(fast ? .077 : .198));
    }
    double at(double s) const {
        if (!strength_ || s<=0. || s>=length_) return 0.;
        return strength_*(offset(arcs_[0],s)+offset(arcs_[1],s)+offset(arcs_[2],s));
    }
};

// Integrate a tangent instead of offsetting a line at the apex. A mirrored
// pair of approaches leads through one broad reversal, then departs on the
// original heading. The sine is antisymmetric so the two ends line up.
inline void reversal(std::vector<Point>& line,Point end,double angle) {
    const auto a=line.back();
    const auto axis=glm::normalize(end-a);
    const Point normal(-axis.y,axis.x);
    constexpr int steps=144;
    Point integrated{};
    std::array<Point,steps> path;
    for (int i=0;i<steps;++i) {
        const double heading=angle*std::sin((i+.5)*(2.*std::numbers::pi/steps));
        integrated+=Point(std::cos(heading),std::sin(heading));
        path[i]=integrated;
    }
    const double scale=glm::distance(a,end)/integrated.x;
    for (int i=0;i<steps-1;++i) line.push_back(a+(axis*path[i].x+normal*path[i].y)*scale);
    line.push_back(end);
}

} // namespace town::province
