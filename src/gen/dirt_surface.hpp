#pragma once

#include "grid.hpp"
#include "noise.hpp"
#include "roads.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

namespace gen::dirt {

// Only through strips use metres across and along the road. Driveways,
// farms, caps and clipped bend fans retain their existing texture mapping.
inline constexpr std::uint32_t kStrip = 0x44520000u;
inline constexpr double kWheel = .76;

struct Section {
    double half,weight,rise,camber,wear,tilt;
    double height(double x) const {
        const double t=x/half;
        const double crown=std::max(0.,1.-t*t);
        const double lane=half<2.4 ? 0. : std::copysign(half*.5,x);
        const double dist=std::abs(std::abs(x-lane)-kWheel);
        const double rut=1.-glm::smoothstep(.06,.48,dist);
        const double gouge=wear*(1.+tilt*t)*rut;
        // Never dig into the underlying terrain or change a bank seam.
        return weight*crown*std::max(0.,rise+camber*t-gouge);
    }
};

class Profile {
    struct Flat { glm::dvec2 a, b; double radius; };
    std::vector<Flat> flats_;
    std::vector<glm::dvec2> decks_;
    double half_;
    std::uint64_t seed_;
public:
    Profile(const town::Road& r,const std::vector<const town::Road*>& roads,
            glm::dvec2 origin,std::uint64_t seed):half_(r.width*.5),seed_(seed) {
        // Keep the original grade through junctions and loose ends, as
        // well as tight turns that need a separate outer pavement fan.
        const auto add=[&](glm::dvec2 a,glm::dvec2 b,double radius) {
            const double reach=radius+22.;
            if (glm::any(glm::greaterThan(glm::min(a,b),origin+grid::kCellSize+reach)) ||
                glm::any(glm::lessThan(glm::max(a,b),origin-reach))) return;
            flats_.push_back({a,b,radius});
        };
        add(r.pts.front(),r.pts.front(),half_);
        add(r.pts.back(),r.pts.back(),half_+(r.deadEnd ? 3.5 : 0.));
        for (std::size_t i=1;i+1<r.pts.size();++i) {
            const auto p=r.pts[i],a=p-r.pts[i-1],b=r.pts[i+1]-p;
            const double la=glm::length(a),lb=glm::length(b);
            const double turn=std::abs(a.x*b.y-a.y*b.x);
            const double limit=std::min(.9,.85*std::min(la,lb)/r.width);
            if (turn>=limit*(la*lb+glm::dot(a,b))) add(p,p,half_);
        }
        for (const auto* other:roads) if (other!=&r)
            for (std::size_t i=1;i<other->pts.size();++i)
                add(other->pts[i-1],other->pts[i],other->halfCorridor()+half_);
    }

    void bridge(double from,double to) { decks_.emplace_back(from,to); }

    std::uint32_t tag() const { return kStrip | std::uint32_t(std::lround(half_*100.)); }

    std::vector<double> offsets() const {
        if (half_<2.4) {
            const double shoulder=(half_+kWheel)*.5;
            return {-half_,-shoulder,-kWheel,0.,kWheel,shoulder,half_};
        }
        const double lane=half_*.5;
        return {-half_,-lane-kWheel,-lane,-lane+kWheel,0.,lane-kWheel,lane,lane+kWheel,half_};
    }

    Section at(glm::dvec2 centre,double arc) const {
        double gap=9.;
        // The deck mesh is graded separately. Fade to that exact grade
        // before each abutment, even when it lies in another cell.
        for (auto span:decks_) gap=std::min(gap,std::max(span.x-arc,arc-span.y));
        for (const auto& f:flats_) {
            gap=std::min(gap,town::segmentDistance(centre,f.a,f.b)-f.radius);
            if (gap<=1.) return {half_,0.,0.,0.,0.,0.};
        }
        const double weight=glm::smoothstep(1.,9.,gap);
        // Long rolls in the packed base, shorter washouts, and unequal
        // compaction in each rut. The station is continuous across cells.
        const auto grade=[&](double run,double phase) {
            return noise::gradient(seed_,{arc/run,phase});
        };
        return {half_,weight,.112+.046*grade(18.,.2)+.018*grade(4.3,1.6),
                .024*grade(9.,3.2),.042+.025*grade(5.5,6.1),.42*grade(8.7,9.3)};
    }
};

} // namespace gen::dirt
