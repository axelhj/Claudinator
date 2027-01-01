#pragma once

#include "quarry.hpp"

#include <algorithm>
#include <vector>

namespace town {

class MapQuarries {
    std::vector<terrain::Quarry> sites_;
    std::size_t next_=0;
public:
    void load(const terrain::Quarries* field) {
        if (!field) return;
        const auto all=field->all();
        sites_.assign(all.begin(),all.end());
    }
    bool empty() const { return sites_.empty(); }

    // Keep the marker and travel target clear of traffic and machinery.
    static glm::dvec2 entry(const terrain::Quarry& q) {
        return q.gate()+q.inward*(q.shoulder+15.);
    }
    static glm::dvec2 focus(const terrain::Quarry& q) {
        return q.centre-q.inward*45.;
    }
    const terrain::Quarry* cycle(glm::dvec2 player) {
        if (empty()) return nullptr;
        if (next_==0) {
            std::stable_sort(sites_.begin(),sites_.end(),[&](const auto& a,const auto& b) {
                return glm::distance(entry(a),player)<glm::distance(entry(b),player);
            });
        }
        const auto* site=&sites_[next_];
        next_=(next_+1)%sites_.size();
        return site;
    }
    const terrain::Quarry* under(glm::dvec2 p,double mpp) const {
        if (mpp>140.) return nullptr;
        for (const auto& q:sites_) if (glm::distance(p,entry(q))<mpp*9.) return &q;
        return nullptr;
    }
    template<typename Mark>
    void visible(glm::dvec2 p,double range,Mark mark) const {
        for (const auto& q:sites_) if (glm::distance(p,entry(q))<range) mark(entry(q));
    }
    template<typename Draw>
    void haulRoads(glm::dvec2 centre,double range,Draw draw) const {
        for (const auto& q:sites_) {
            if (glm::distance(centre,q.centre)>range+q.reach()) continue;
            auto p=q.gate();
            const auto segment=[&](glm::dvec2 end) { draw(p,end); p=end; };
            if (q.largeWedge()) segment(glm::mix(p,q.bend(0.),.5));
            for (int i=0;i<8;++i) segment(q.bend(double(i)/8));
            for (int i=0;i<=64;++i) segment(q.ramp(double(i)/64));
        }
    }
};

}
