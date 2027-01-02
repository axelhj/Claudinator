#pragma once

#include "gen/colliders.hpp"
#include "physics.hpp"
#include "fire_scars.hpp"
#include "patrol_pads.hpp"
#include <unordered_map>

namespace town { class DrivePaving; }

struct PlayCell {
    grid::CellCoord cell;
    bool loaded = false;
    std::vector<JPH::BodyID> bodies;
    std::vector<std::vector<JPH::BodyID>> buildingBodies;
    std::vector<gen::Placement> buildings;
    town::PatrolPads pads{};
    std::vector<std::vector<JPH::BodyID>> extras{};
    std::vector<gen::ColliderPost> posts{};
    std::vector<JPH::BodyID> postBodies{};
    int showroom=-1;
    std::vector<std::size_t> towers{};
    std::array<JPH::BodyID,2> glass{};
    std::size_t missingTrees=0, bareTrees=0;

    void survivingPosts(const fire::Cell& damage, std::vector<gen::ColliderPost>& out) const {
        const fire::DamagedRoots roots(damage);
        for (auto p : posts) {
            if (roots.missing(p.base) || damage.cut(p.base,1.45f)) continue;
            if (const auto* t=roots.snag(p.base)) p.height=t->height+.2f;
            out.push_back(p);
        }
    }

    std::shared_ptr<town::DrivePaving> paving{};
    std::vector<glm::vec3> ground{};
    std::vector<JPH::BodyID> surface{};
    std::unordered_map<std::size_t,std::vector<JPH::BodyID>> rubble{};
    struct Debris { std::size_t cuts=0,roofCuts=0; std::vector<JPH::BodyID> bodies; };
    std::unordered_map<std::size_t,Debris> debris{};
    struct Remains { fire::Stage stage; std::vector<JPH::BodyID> bodies; };
    std::unordered_map<std::size_t,Remains> shells{};
};
