#pragma once

#include "plan.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace town::mountain {

// Each row is one station on the prospective shelf. Test inexpensive
// conflicts before sampling thousands of terrain points. The lateral
// search is at most 48 lanes wide, so a single word holds a whole row.
class Corridor {
public:
    using Mask=std::uint64_t;
    static constexpr int maxWidth=48;

private:
    using Point=glm::dvec2;
    Point start_,axis_,side_;
    double step_,pitch_;
    int width_,steps_;
    std::vector<Mask> open_;

    static Mask range(int lo,int hi) {
        return lo>hi ? 0 : (Mask{1}<<(hi+1))-(Mask{1}<<lo);
    }
    static Mask neighbours(Mask lanes) {
        return lanes | lanes<<1 | lanes>>1 | lanes<<2 | lanes>>2 | lanes<<3 | lanes>>3;
    }
    void exclude(Point centre,double radius) {
        const auto delta=centre-start_;
        const double x=glm::dot(delta,axis_),y=glm::dot(delta,side_);
        if (x< -radius || y< -radius || x>step_*steps_+radius || y>pitch_*(width_-1)+radius) return;
        const int from=std::max(0,int(std::ceil((x-radius)/step_)));
        const int to=std::min(steps_,int(std::floor((x+radius)/step_)));
        for (int i=from;i<=to;++i) {
            const double dx=x-i*step_,dy=std::sqrt(std::max(0.,radius*radius-dx*dx));
            const int left=std::max(0,int(std::ceil((y-dy)/pitch_)));
            const int right=std::min(width_-1,int(std::floor((y+dy)/pitch_)));
            open_[i]&=~range(left,right);
        }
    }

public:
    Corridor(Point start,Point end,Point side,double step,double pitch,int width,int steps)
        : start_(start),axis_(glm::normalize(end-start)),side_(side),step_(step),pitch_(pitch),
          width_(std::min(width,maxWidth)),steps_(steps),open_(steps+1) {
        for (int i=0;i<=steps_;++i) {
            const int room=std::min(i,steps_-i);
            open_[i]=range(std::min(room*2,4),std::min(room*3,width_-1));
        }
    }

    bool clear(const Plan& plan) {
        const auto mid=start_+axis_*(.5*step_*steps_);
        const double reach=std::hypot(.5*step_*steps_,pitch_*(width_-1));
        for (const auto& hood:plan.hoods()) {
            const double radius=hood.reach*1.30+88.;
            if (glm::distance(mid,hood.centre)<=reach+radius) exclude(hood.centre,radius);
        }
        // A farm can sit outside the corridor while its driveway cuts
        // through it. Leave space for the bank and later corner smoothing.
        for (const Track& farm:plan.tracksIn(mid-(reach+110.),mid+(reach+110.))) {
            if (farm.pts.empty()) continue;
            exclude(farm.pts.front(),104.);
            if (glm::distance(mid,glm::clamp(mid,farm.lo,farm.hi))>reach+36.) continue;
            for (std::size_t k=1;k<farm.pts.size();++k) {
                const auto a=farm.pts[k-1],b=farm.pts[k];
                const int n=std::max(1,int(std::ceil(glm::distance(a,b)/20.)));
                for (int i=1;i<=n;++i) exclude(glm::mix(a,b,double(i)/n),34.);
            }
        }
        // Search from both junctions. Only survey the remaining connected
        // strip. The finished curve still has to pass full clearance tests.
        if (!open_.front() || !open_.back()) return false;
        for (int i=1;i<=steps_;++i)
            if (!(open_[i]&=neighbours(open_[i-1]))) return false;
        for (int i=steps_;i>0;--i) open_[i-1]&=neighbours(open_[i]);
        return true;
    }
    // The survey can move at most three lanes per station. Follow
    // plausible bends within eight lanes of the proposed sweep.
    Mask candidates(int i,Mask previous,double target) const {
        const auto band=range(std::max(0,int(std::ceil(target-8.))),
                              std::min(width_-1,int(std::floor(target+8.))));
        return open_[i]&neighbours(previous)&band;
    }
};

}
