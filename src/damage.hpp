#pragma once

#include "grid.hpp"
#include "dugout.hpp"

#include <glm/glm.hpp>

#include <algorithm>
#include <cstdint>
#include <memory>
#include <vector>

namespace fire {

enum class Stage : std::uint8_t { Ignition, Room, Spread, Vented, Scorched, Collapsed, Rubble };

struct Structure {
    std::uint64_t seed{};
    Stage stage=Stage::Ignition;
    glm::vec3 hit{}; // local to the building
    float bottom=0, top=0, radius=0;
    int floors=1;
    bool house=false;
    std::vector<glm::vec3> broken{};
    bool ruined() const { return stage==Stage::Collapsed || stage==Stage::Rubble; }
    bool burning() const { return stage<=Stage::Vented; }
    bool affected(glm::vec3 local) const {
        return local.y>=bottom-.04f && local.y<=top+.04f &&
               glm::distance(glm::vec2(local.x,local.z),glm::vec2(hit.x,hit.z))<=radius;
    }
};

struct Trunk {
    glm::vec3 base;
    float radius, height;
    float crown=0, top=0; // Dense foliage radius and tip above root.
    float tip() const { return top>0.f ? top : height*2.65f; }
};

struct Scorch {
    glm::vec3 centre;
    glm::vec2 slope;
    float radius;
    bool ownsDecal;
    bool dropped=false;
};

// Immutable per-cell changes travel with each asynchronous mesh request.
// Positions are relative to the owning cell, including trees along its edge.
struct Cell {
    grid::CellCoord coord{};
    std::vector<Structure> buildings;
    std::vector<Trunk> trees;
    std::vector<glm::vec3> uprooted{};
    std::vector<Scorch> marks{};
    std::vector<battle::Dugout> excavations{};
    bool cut(glm::vec3 local,float margin=0.f) const {
        if (excavations.empty()) return false;
        const auto o=grid::cellOrigin(coord);
        const glm::dvec3 p(o.x+local.x,local.y,o.y+local.z);
        for (auto& d:excavations) if (d.near(p,margin)) return true;
        return false;
    }
    // Also used for a strike that arrived before the parked cars and
    // ground cover in this cell streamed into the physics world.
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
