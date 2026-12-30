#pragma once

#include "grid.hpp"

#include <algorithm>
#include <array>
#include <bitset>
#include <cmath>
#include <memory>
#include <span>
#include <unordered_map>
#include <vector>

namespace terrain {

// The radial outline is shared by the rendered edge, swimming and the
// excavated basin. Three- and five-lobed offsets break up the oval outline.
struct Pond {
    glm::dvec2 centre{}, axis{1.,0.}, half{};
    float surface=0.f, depth=0.f;
    double blend=0., bend=0., scallop=0.;
    bool urban=false;
    // An eccentric rocky knob left above the waterline in a broad basin.
    // The lee end has room for a building; the two flanks are not mirror images.
    double islet=0.;
    enum class Rim { Natural, Canal, Dam };
    Rim rim=Rim::Natural;
    float inlet=0.f; // Signed indentation on one long bank of a small pond.
    glm::dvec2 islandCentre() const {
        return centre+axis*(.43*half.x)+glm::dvec2(-axis.y,axis.x)*(.097*half.y);
    }
    double inland(glm::dvec2 p) const {
        const auto d=p-islandCentre();
        const auto q=glm::dvec2(glm::dot(d,axis),axis.x*d.y-axis.y*d.x);
        const double x=q.x/islet;
        const double length=glm::length(glm::dvec2(q.x*.84,q.y+islet*.12*std::sin(x*4.)));
        return islet-length;
    }


    double reach() const { return half.x*1.16+blend; }
    double radius(glm::dvec2 d) const {
        const double x=d.x, y=d.y;
        // An elongated basin with quay walls, or a straight dam face.
        // The rounded corners stay within the original clearance envelope.
        if (rim==Rim::Canal) return .96/std::sqrt(std::sqrt(x*x*x*x+y*y*y*y));
        if (rim==Rim::Dam && x>.79) return .79/x;
        double r=1.+bend*x*(4.*x*x-3.)+scallop*y*(5.-y*y*(20.-16.*y*y));
        if (half.x>=490.) {
            // Satellite bays soften a long oval rim. Evaluate in unit
            // directions to keep the shore continuous past either axis.
            const double a=8.*x-4.*y+29.*bend;
            const double b=14.*y+5.*x+51.*scallop;
            r=1.+.54*(r-1.)+.043*std::sin(a)+.019*std::sin(b)+.011*std::sin(a-b);
        }
        if (inlet*y<=0.) return r;
        const double c=y*y*y*y;
        return r-std::abs(inlet)*c*c;
    }
    glm::dvec2 edge(glm::dvec2 d) const {
        const auto q=d*radius(d)*half;
        return centre+axis*q.x+glm::dvec2(-axis.y,axis.x)*q.y;
    }
    // Radial distance in metres, negative under water.
    double bank(glm::dvec2 p) const {
        const auto delta=p-centre;
        const auto local=glm::dvec2(glm::dot(delta,axis),axis.x*delta.y-axis.y*delta.x)/half;
        const double r=glm::length(local);
        const double rim=r<1.e-9 ? -half.y : glm::length(delta)*(1.-radius(local/r)/r);
        return islet>0. ? std::max(rim,inland(p)) : rim;
    }
    double depthAt(double distance) const {
        // In the channel between island and rim both banks slope into
        // a deeper bed. Leave a flat patch at the centre of the lake.
        const double width=islet>0. ? .345*half.x-islet : half.y;
        const double t=std::clamp(1.+distance/width,0.,1.);
        return depth*(1.-t*t);
    }
};

class SmallLakes;
class Ponds {
    std::vector<Pond> ponds_;
    std::unordered_map<std::uint64_t,std::vector<unsigned>> index_;
    std::bitset<65536> occupied_;
    std::shared_ptr<const SmallLakes> field_;
    static glm::ivec2 bin(glm::dvec2 p) { return glm::ivec2(glm::floor(p/512.)); }
    static unsigned slot(glm::ivec2 b) { return (unsigned(b.x)*379u+unsigned(b.y))&65535u; }

public:
    const SmallLakes* field() const { return field_.get(); }
    explicit Ponds(std::vector<Pond> ponds={},std::shared_ptr<const SmallLakes> field={})
        : ponds_(std::move(ponds)),field_(std::move(field)) {
        for (unsigned i=0; i<ponds_.size(); ++i) {
            const auto& lake=ponds_[i];
            const double reach=lake.reach()+grid::kCellSize;
            const auto lo=bin(lake.centre-reach), hi=bin(lake.centre+reach);
            for (int z=lo.y; z<=hi.y; ++z) for (int x=lo.x; x<=hi.x; ++x) {
                index_[grid::pack(x,z)].push_back(i);
                occupied_.set(slot({x,z}));
            }
        }
    }
    std::span<const Pond> all() const { return ponds_; }
    std::span<const unsigned> near(glm::dvec2 p) const {
        if (ponds_.empty()) return {};
        const auto b=bin(p);
        if (!occupied_[slot(b)]) return {};
        const auto it=index_.find(grid::pack(b.x,b.y));
        if (it==index_.end()) return {};
        return it->second;
    }
    const Pond* at(glm::dvec2 p,double margin=0.) const {
        const auto covers=[&](const Pond& lake) {
            const auto d=glm::abs(p-lake.centre);
            return std::max(d.x,d.y)<lake.reach()+margin && lake.bank(p)<margin;
        };
        if (margin<=grid::kCellSize) {
            for (const auto i:near(p)) if (covers(ponds_[i])) return &ponds_[i];
        } else {
            for (const auto& lake:ponds_) if (covers(lake)) return &lake;
        }
        return nullptr;
    }
    double shapeGround(glm::dvec2 p, double ground) const {
        for (const auto i:near(p)) {
            const auto& lake=ponds_[i];
            const auto d=glm::abs(p-lake.centre);
            if (std::max(d.x,d.y)>=lake.reach()) continue;
            const double distance=lake.bank(p);
            if (distance<0.) return lake.surface-lake.depthAt(distance);
            if (lake.islet>0.) {
                const double dry=lake.inland(p);
                if (dry>=0.) {
                    // A shelf beneath the house, then a short walk down to the shore.
                    const double edge=std::min(.15*dry,.83);
                    return lake.surface+glm::mix(edge,2.38,glm::smoothstep(3.,.58*lake.islet,dry));
                }
            }
            if (distance>=lake.blend) continue;
            const double edge=lake.surface+std::min(.78,distance*.15);
            return glm::mix(edge,ground,glm::smoothstep(2.,lake.blend,distance));
        }
        return ground;
    }
};

}
