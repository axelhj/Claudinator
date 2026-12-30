#pragma once

#include "airfields.hpp"
#include "harbour.hpp"

#include <algorithm>
#include <unordered_map>

namespace town {

// Built for one survey in which neither the ports nor the airstrips
// change. Coarse bins are conservative, exact clearance still comes
// from the runway, crossing strip and quay footprints.
class SiteClearance {
public:
    SiteClearance(const std::vector<Airfield>& fields,const std::vector<Harbour>& ports,double limit)
        : fields_(fields),ports_(ports),limit_(limit) {
        for (const auto& a:fields) {
            double u=a.length*.5+kPadEnd;
            double v=std::max(std::abs(a.padFront()),a.apronTo()+kPadBack);
            if (a.widebodyAirport()) {
                u=std::max({u,std::abs(hub::left),std::abs(hub::right)});
                v=std::max(v,hub::halfLength+kPadEnd);
            }
            cover(a.centre,u+v,[&](Bin& b) { b.strips.push_back(&a); });
        }
        for (const auto& h:ports)
            cover(h.shore,h.halfWidth+std::max(h.yardDepth,60.),[&](Bin& b) { b.quays.push_back(&h); });
    }

    bool onAirfield(glm::dvec2 p,double margin) const {
        if (margin>limit_) {
            for (const auto& a:fields_) if (a.covers(p,margin)) return true;
            return false;
        }
        const auto key=bin(p);
        const auto it=bins_.find(grid::pack(key.x,key.y));
        if (it!=bins_.end())
            for (const auto* a:it->second.strips) if (a->covers(p,margin)) return true;
        return false;
    }
    bool onHarbour(glm::dvec2 p,double margin) const {
        if (margin>limit_) {
            for (const auto& h:ports_) if (h.covers(p,margin)) return true;
            return false;
        }
        const auto key=bin(p);
        const auto it=bins_.find(grid::pack(key.x,key.y));
        if (it!=bins_.end())
            for (const auto* h:it->second.quays) if (h->covers(p,margin)) return true;
        return false;
    }

    bool blocked(glm::dvec2 p,double strip,double quay) const {
        if (strip>limit_ || quay>limit_) {
            for (const auto& a:fields_) if (a.covers(p,strip)) return true;
            for (const auto& h:ports_) if (h.covers(p,quay)) return true;
            return false;
        }
        const auto key=bin(p);
        const auto it=bins_.find(grid::pack(key.x,key.y));
        if (it==bins_.end()) return false;
        for (const auto* a:it->second.strips) if (a->covers(p,strip)) return true;
        for (const auto* h:it->second.quays) if (h->covers(p,quay)) return true;
        return false;
    }

private:
    struct Bin {
        std::vector<const Airfield*> strips;
        std::vector<const Harbour*> quays;
    };
    static glm::ivec2 bin(glm::dvec2 p) { return glm::ivec2(glm::floor(p/8192.)); }
    template<class Add>
    void cover(glm::dvec2 p,double reach,Add add) {
        const double r=reach+2.*limit_+1.;
        const auto lo=bin(p-r),hi=bin(p+r);
        for (int z=lo.y;z<=hi.y;++z) for (int x=lo.x;x<=hi.x;++x) add(bins_[grid::pack(x,z)]);
    }
    const std::vector<Airfield>& fields_;
    const std::vector<Harbour>& ports_;
    const double limit_;
    std::unordered_map<std::uint64_t,Bin> bins_;
};

} // namespace town
