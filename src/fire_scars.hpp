#pragma once

#include "forest_fire.hpp"

#include <span>
#include <unordered_map>
#include <unordered_set>

namespace fire {

// Most cells have just one or two knocked-down trees. In a burnt forest
// indexing avoids a full scan for every grass card, bush and collider.
class DamagedRoots {
    struct Hash {
        std::size_t operator()(glm::vec3 p) const {
            auto bits=[](float v){return v==0.f ? 0u : std::bit_cast<std::uint32_t>(v);};
            return rng::hash(0x536e6167u,bits(p.x),bits(p.y),bits(p.z));
        }
    };
    const Cell& cell_;
    std::unordered_set<glm::vec3,Hash> missing_;
    std::unordered_map<glm::vec3,const Trunk*,Hash> burnt_;
public:
    explicit DamagedRoots(const Cell& cell) : cell_(cell) {
        if (cell.uprooted.size()>=24) {
            missing_.reserve(cell.uprooted.size());
            missing_.insert(cell.uprooted.begin(),cell.uprooted.end());
        }
        if (cell.trees.size()>=24) {
            burnt_.reserve(cell.trees.size());
            for (const auto& t:cell.trees) burnt_.try_emplace(t.base,&t);
        }
    }

    bool missing(glm::vec3 p) const {
        return missing_.empty() ? cell_.missing(p) : missing_.contains(p);
    }
    const Trunk* snag(glm::vec3 p) const {
        if (burnt_.empty()) {
            for (const auto& t:cell_.trees) if (t.base==p) return &t;
            return nullptr;
        }
        const auto it=burnt_.find(p);
        return it==burnt_.end() ? nullptr : it->second;
    }
    bool burnt(glm::vec3 p) const { return snag(p)!=nullptr; }
};

// A sleeping forest retains an eight by eight mask per 256 m cell. Use
// exactly the same generated roots for the rendered and physical forest.
inline void expandScars(Cell& cell,std::span<const Trunk> roots) {
    if (!cell.burntPatches) return;
    std::unordered_set<std::uint64_t> seen;
    const auto key=[&](glm::vec3 base){return rootKey({cell.coord,{base,0,0}});};
    for (const auto& t:cell.trees) seen.insert(key(t.base));
    for (auto base:cell.uprooted) seen.insert(key(base));
    for (const auto& t:roots) {
        if (!cell.scorched(t.base) || !seen.insert(key(t.base)).second) continue;
        if (t.shrub()) cell.uprooted.push_back(t.base);
        else cell.charTree(t,cell.charredAt);
    }
    cell.burntPatches=0;
}

}
