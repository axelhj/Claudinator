#pragma once

#include "province.hpp"
#include "rng.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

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

// A long change of bearing survives on a regional chart. Shorter turns
// ride on that alignment. Slow roads have a larger lateral slope at both
// scales and reverse direction more frequently.
class Course {
    static constexpr double tau=2.*std::numbers::pi;
    double phase_,period_,length_,wave_,pitch_,strength_;
    bool fast_,winding_;
public:
    Course(std::uint64_t seed,Alignment style,bool fast,double length,double strength)
        : length_(length),strength_(strength),fast_(fast),winding_(style!=Alignment::Sweeping) {
        Rng r(rng::hash(seed,0x119C));
        phase_=r.uniform(-3.14f,3.14f);
        period_=fast ? r.uniform(24000,42000) : r.uniform(10500,21200);
        wave_=fast ? r.uniform(3500,5900) : r.uniform(1250,2200);
        pitch_=fast ? r.uniform(1750,2800) : r.uniform(360,650);
        if (style==Alignment::Straight) strength_=0.;
    }

    double at(double s) const {
        if (!strength_ || s<=0. || s>=length_) return 0.;
        const double edge=std::min(s,length_-s);
        const auto band=[&](double period,double ratio,double phase) {
            const double n=std::min(length_,period);
            const double fade=glm::smoothstep(0.,n*.46,edge);
            return n*ratio*fade*std::sin(tau*s/period+phase);
        };
        const double scale=winding_ ? 1. : .68;
        const double large=band(period_,fast_ ? .051 : .072,phase_);
        const double middle=band(wave_,fast_ ? .045 : .062,-phase_+.51);
        const double fine=band(pitch_,fast_ ? .022 : .042,phase_+.84);
        return strength_*(scale*(large+middle)+(winding_ ? fine : .25*fine));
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
