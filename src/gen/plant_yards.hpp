#pragma once

#include "gen/parcel_geometry.hpp"
#include "gen/parcel_ground.hpp"
#include "grid.hpp"

#include <algorithm>
#include <array>
#include <span>
#include <vector>

namespace gen {

// Only the buildings a given canopy can reach affect pruning. Include
// the adjoining cells, patios, and the complete paved polygon of a shop.
// The receiving bin is clamped at the edge for overhanging gardens.
class PlantYards {
    static constexpr int bins=8;
    static constexpr float width=float(grid::kCellSize)/bins;
    struct Site {
        const Placement* building;
        parcel::Ring paving;
        glm::ivec2 lo,hi;
    };
    using Index=std::array<std::size_t,bins*bins+1>;
    Index start_{};
    std::vector<Site> sites_;
    std::vector<std::size_t> owners_;

    static glm::ivec2 bin(glm::vec2 p) {
        return glm::ivec2(glm::clamp(p/width,glm::vec2(0),glm::vec2(bins-1)));
    }
    template<class Visit>
    static void each(const Site& site,Visit visit) {
        for (int j=site.lo.y;j<=site.hi.y;++j)
            for (int i=site.lo.x;i<=site.hi.x;++i) visit(j*bins+i);
    }

public:
    PlantYards(std::span<const Placement> buildings,float margin) {
        sites_.reserve(buildings.size());
        for (const auto& b:buildings) {
            const auto paving=parcel::pavingRing(b);
            auto extent=glm::max(glm::abs(b.footprint.min),glm::abs(b.footprint.max));
            if (b.patio.present())
                extent=glm::max(extent,glm::max(glm::abs(b.patio.bounds.min),glm::abs(b.patio.bounds.max)));
            if (paving.count)
                for (auto v:parcel::inset(paving,-.25f)) extent=glm::max(extent,glm::abs(v));
            const auto f=glm::abs(b.forward);
            const auto half=glm::vec2(f.y,f.x)*extent.x+f*extent.y+margin+.01f;
            const auto& site=sites_.emplace_back(&b,paving,bin(b.centre-half),bin(b.centre+half));
            each(site,[&](int k){ ++start_[k+1]; });
        }
        for (std::size_t i=1;i<start_.size();++i) start_[i]+=start_[i-1];
        owners_.resize(start_.back());
        auto write=start_;
        for (std::size_t i=0;i<sites_.size();++i)
            each(sites_[i],[&](int k){ owners_[write[k]++]=i; });
    }

    // Distances at or beyond the original margin all leave the plant
    // intact. Keep the true perpendicular distance to any nearer wall.
    float room(glm::vec2 q) const {
        float gap=1.e9f;
        const auto key=bin(q);
        const auto index=key.y*bins+key.x;
        for (auto i=start_[index];i<start_[index+1];++i) {
            const auto& site=sites_[owners_[i]];
            const auto& b=*site.building;
            const auto d=q-b.centre;
            const glm::vec2 local(glm::dot(d,glm::vec2(b.forward.y,-b.forward.x)),glm::dot(d,b.forward));
            if (site.paving.count && site.paving.contains(local,-.25f)) return 0.f;
            gap=std::min(gap,parcel::distance(b.footprint,b.outline,local));
            if (b.patio.present()) gap=std::min(gap,b.patio.distance(local));
        }
        return gap;
    }
};

} // namespace gen
