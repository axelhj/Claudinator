#pragma once

#include "grid.hpp"
#include "dugout.hpp"
#include "structural_damage.hpp"

#include <glm/glm.hpp>

#include <algorithm>
#include <cstdint>
#include <memory>
#include <vector>

namespace fire {

enum class Stage : std::uint8_t { Ignition, Room, Spread, Vented, Scorched, Collapsed, Shell, Rubble };

struct BurnArea {
    Stage stage=Stage::Ignition;
    glm::vec3 hit{};
    float bottom=0, top=0, radius=0;
    bool covers(glm::vec3 local) const {
        return radius>0.f && local.y>=bottom-.04f && local.y<=top+.04f &&
               glm::distance(glm::vec2(local.x,local.z),glm::vec2(hit.x,hit.z))<=radius;
    }
};

struct Breach {
    glm::vec3 hit{};
    float bottom{}, top{}, radius{};
    bool heavy=false;
    bool glassOnly=false; // Vented windows leave concrete, support and cladding in place.
    bool airborne=false; // Transient only. Restored debris is already on the ground.
    bool roof=false; // The impact also opens the ceiling and the equipment above it.
    bool covers(glm::vec3 p) const {
        if (radius<=0.f) return false;
        const glm::vec2 d(p.x-hit.x,p.z-hit.z);
        return p.y>=bottom && p.y<=top && glm::dot(d,d)<=radius*radius;
    }
};

inline constexpr int kSlabFailureHits=4;
inline int deckHits(const std::vector<Breach>& cuts,float base,bool settledOnly=false) {
    return int(std::count_if(cuts.begin(),cuts.end(),[&](const auto& cut) {
        return cut.heavy && cut.bottom==base && (!settledOnly || !cut.airborne);
    }));
}
inline bool slabGone(const std::vector<Breach>& cuts,float base) {
    return base>0.f && deckHits(cuts,base)>=kSlabFailureHits;
}

struct Structure : BurnArea {
    std::uint64_t seed{};
    int floors=1;
    bool house=false;
    std::vector<glm::vec3> broken{};
    std::vector<BurnArea> extra;
    bool steel=false, industrial=false;
    std::vector<Breach> breaches;
    StructuralDamage damage{};
    std::size_t settled() const {
        return std::count_if(breaches.begin(),breaches.end(),[](const auto& cut){return !cut.glassOnly && !cut.airborne;});
    }
    bool ruined() const { return stage>=Stage::Collapsed; }
    bool burning() const {
        return stage<=Stage::Vented || std::any_of(extra.begin(),extra.end(),
            [](const auto& a){return a.stage<=Stage::Vented;});
    }
    const BurnArea* area(glm::vec3 local) const {
        const BurnArea* result=covers(local) ? this : nullptr;
        for (const auto& a:extra) if (a.covers(local) && (!result || a.stage>result->stage)) result=&a;
        return result;
    }
    bool affected(glm::vec3 local) const { return area(local)!=nullptr; }
};

struct Trunk {
    glm::vec3 base;
    float radius, height;
    float crown=0, top=0; // Dense foliage radius and tip above root.
    // A bush has a crown down to ground level and no woody snag.
    bool shrub() const { return height==0.f && top>0.f; }
    float tip() const { return top>0.f ? top : height*2.65f; }
};

struct Scorch {
    glm::vec3 centre;
    glm::vec2 slope;
    float radius;
    bool ownsDecal;
    bool dropped=false;
};

struct Cell {
    grid::CellCoord coord{};
    std::vector<Structure> buildings;
    std::uint8_t showroomGlass=0; // One showroom per cell, one bit per broken pane.
    std::vector<Trunk> trees;
    std::vector<glm::vec3> uprooted{};
    std::vector<Scorch> marks{};
    std::vector<glm::vec2> burntFences{};
    bool burntFence(glm::vec2 midpoint) const {
        return std::find(burntFences.begin(),burntFences.end(),midpoint)!=burntFences.end();
    }
    std::vector<battle::Dugout> excavations{};
    double charredAt=-1.;
    std::uint64_t burntPatches=0;
    static constexpr int pitch=32;
    static_assert(grid::kCellSize==8*pitch);
    static unsigned patch(glm::vec3 base) {
        const auto axis=[](float v){return unsigned(std::clamp(v/pitch,0.f,7.f));};
        return axis(base.x)+8*axis(base.z);
    }
    bool scorched(glm::vec3 base) const {
        return burntPatches && ((burntPatches>>patch(base))&1u);
    }
    bool unloaded=false; // Transient instruction to release a render snapshot.
    // A single ignition or a compact scar shares a stamp. Split only
    // when a later fire would otherwise reheat an earlier stump.
    std::vector<float> charTimes{};
    double charTime(std::size_t index) const {
        return charTimes.empty() ? charredAt : charTimes[index];
    }
    void noteBurn(double time) {
        if (charTimes.empty() && !trees.empty() && float(time)!=float(charredAt))
            charTimes.assign(trees.size(),float(charredAt));
        charredAt=std::max(charredAt,time);
    }
    void charTree(const Trunk& tree,double time) {
        noteBurn(time);
        if (!charTimes.empty() || float(time)!=float(charredAt)) charTimes.push_back(float(time));
        trees.push_back(tree);
    }
    void removeSnag(glm::vec3 base) {
        for (auto i=trees.size();i>0;--i) if (trees[i-1].base==base) {
            trees.erase(trees.begin()+i-1);
            if (!charTimes.empty()) charTimes.erase(charTimes.begin()+i-1);
        }
    }
    bool cut(glm::vec3 local,float margin=0.f) const {
        if (excavations.empty()) return false;
        const auto o=grid::cellOrigin(coord);
        const glm::dvec3 p(o.x+local.x,local.y,o.y+local.z);
        for (auto& d:excavations) if (d.near(p,margin)) return true;
        return false;
    }
    bool bombed(glm::vec3 centre) const {
        return std::any_of(marks.begin(),marks.end(),[&](const auto& m) {
            const glm::vec2 d(centre.x-m.centre.x,centre.z-m.centre.z);
            return m.dropped && glm::dot(d,d)<=m.radius*m.radius;
        });
    }
    bool missing(glm::vec3 root) const {
        return std::find(uprooted.begin(),uprooted.end(),root)!=uprooted.end();
    }
    const Structure* find(std::uint64_t seed) const {
        for (const auto& b:buildings) if (b.seed==seed) return &b;
        return nullptr;
    }
};
using Snapshot=std::shared_ptr<const Cell>;

}
