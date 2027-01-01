#pragma once

#include "road_bends.hpp"

namespace town {

// Link alternating crests in the lateral offset. Each crest gives one
// continuous left or right turn. The road is tangent at both junctions.
class CountryBends {
    struct Crest { double at, offset; };
    std::vector<Crest> crests_;
    std::vector<Bend> ordinary_;
public:
    CountryBends(double length,Rng rng,bool through) {
        Rng style=rng;
        if (!through || length<1100. || !style.chance(.33f)) {
            ordinary_=bends(length,rng);
            return;
        }
        const int count=int(std::round(length*style.uniform(3.3f,6.6f)/1000.));
        const double spacing=length/(count+1);
        double sign=style.chance(.5f)?1.:-1.;
        crests_.push_back({0.,0.});
        for (int i=1;i<=count;++i) {
            const bool tight=style.chance(.10f);
            const double radius=tight ? style.uniform(63,84) : style.uniform(130,265);
            const double amplitude=std::min(spacing*(tight?.20:.155),spacing*spacing/(12.*radius));
            crests_.push_back({spacing*(i+style.uniform(-.075f,.075f)),sign*amplitude});
            sign=-sign;
        }
        crests_.push_back({length,0.});
    }
    double offset(double s) const {
        if (crests_.empty()) return bendOffset(ordinary_,s);
        const auto next=std::lower_bound(crests_.begin()+1,crests_.end()-1,s,
                                        [](Crest c,double x){ return c.at<x; });
        const auto& prev=*(next-1);
        return glm::mix(prev.offset,next->offset,glm::smoothstep(prev.at,next->at,s));
    }
};

}
