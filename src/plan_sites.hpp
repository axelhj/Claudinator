#pragma once

#include "abandoned.hpp"
#include "site_clearance.hpp"
#include "railway.hpp"
#include "tracks.hpp"

#include <algorithm>
#include <array>
#include <memory>
#include <mutex>
#include <span>

namespace gen::greenway { struct Bed; struct Gates; }

namespace town {

struct PlanSites final : SiteClearance {
    using SiteClearance::SiteClearance;
    std::vector<Railway> expressRoutes;
    std::vector<abandoned::Field> abandonedFields;
    // District foliage, driving friction and static meshes all ask for the
    // same local path survey. Capacity is fixed regardless of distance flown.
    std::mutex greenwayLock;
    std::array<std::shared_ptr<const gen::greenway::Bed>,256> greenways;
    std::unordered_map<std::uint64_t,std::shared_ptr<const gen::greenway::Gates>> parkGates;
    void placeAbandoned(const Plan& plan,terrain::Island& land,glm::ivec2 home);
    using Point=glm::dvec2;
    using Ids=std::vector<std::uint32_t>;
    static constexpr double halo=96.;
    static glm::ivec2 cell(Point p) { return glm::ivec2(glm::floor(p/2048.)); }

    void index(const std::vector<Track>& tracks) {
        for (std::uint32_t id=0;id<tracks.size();++id) {
            const auto lo=cell(tracks[id].lo-halo),hi=cell(tracks[id].hi+halo);
            for (int z=lo.y;z<=hi.y;++z) for (int x=lo.x;x<=hi.x;++x)
                tracks_[grid::pack(x,z)].push_back(id);
        }
    }

    std::span<const std::uint32_t> bucket(glm::ivec2 c) const {
        const auto it=tracks_.find(grid::pack(c.x,c.y));
        if (it==tracks_.end()) return {};
        return it->second;
    }

    template<class Visitor>
    void visit(const std::vector<Track>& tracks,Point min,Point max,Visitor fn) const {
        const auto lo=cell(min),hi=cell(max);
        const auto visitOne=[&](const Track& t) {
            if (t.hi.x>=min.x && t.lo.x<=max.x && t.hi.y>=min.y && t.lo.y<=max.y) fn(t);
        };
        if (lo==hi) {
            for (auto id:bucket(lo)) visitOne(tracks[id]);
        } else if (hi.x-lo.x>64 || hi.y-lo.y>64) {
            for (const auto& t:tracks) visitOne(t);
        } else {
            Ids hits;
            for (int z=lo.y;z<=hi.y;++z) for (int x=lo.x;x<=hi.x;++x) {
                const auto ids=bucket({x,z});
                hits.insert(hits.end(),ids.begin(),ids.end());
            }
            std::sort(hits.begin(),hits.end());
            hits.erase(std::unique(hits.begin(),hits.end()),hits.end());
            for (auto id:hits) visitOne(tracks[id]);
        }
    }

private:
    std::unordered_map<std::uint64_t,Ids> tracks_;
};

}
