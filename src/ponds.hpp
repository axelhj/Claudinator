#pragma once

#include "grid.hpp"

#include <algorithm>
#include <array>
#include <bitset>
#include <cmath>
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

    double reach() const { return half.x*1.16+blend; }
    double radius(glm::dvec2 d) const {
        const double x=d.x, y=d.y;
        return 1.+bend*x*(4.*x*x-3.)+scallop*y*(5.-y*y*(20.-16.*y*y));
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
        return r<1.e-9 ? -half.y : glm::length(delta)*(1.-radius(local/r)/r);
    }
    double depthAt(double distance) const {
        const double t=std::clamp(1.+distance/half.y,0.,1.);
        return depth*(1.-t*t);
    }
};

class Ponds {
    std::vector<Pond> ponds_;
    std::unordered_map<std::uint64_t,std::vector<unsigned>> index_;
    std::bitset<65536> occupied_;
    static glm::ivec2 bin(glm::dvec2 p) { return glm::ivec2(glm::floor(p/512.)); }
    static unsigned slot(glm::ivec2 b) { return (unsigned(b.x)*379u+unsigned(b.y))&65535u; }

public:
    explicit Ponds(std::vector<Pond> ponds={}) : ponds_(std::move(ponds)) {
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
            if (distance>=lake.blend) continue;
            const double edge=lake.surface+std::min(.78,distance*.15);
            return glm::mix(edge,ground,glm::smoothstep(2.,lake.blend,distance));
        }
        return ground;
    }
};

}
