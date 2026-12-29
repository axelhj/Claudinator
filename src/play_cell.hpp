#pragma once

#include "gen/colliders.hpp"
#include "physics.hpp"
#include <unordered_map>

// One streamed physics cell and the bodies that change as it takes damage.
struct PlayCell {
    grid::CellCoord cell;
    bool loaded = false;
    std::vector<JPH::BodyID> bodies;
    std::vector<std::vector<JPH::BodyID>> buildingBodies;
    std::vector<gen::Placement> buildings;
    std::vector<std::vector<JPH::BodyID>> extras{};
    std::vector<gen::ColliderPost> posts{};
    std::vector<JPH::BodyID> postBodies{};
    int showroom=-1;
    std::vector<std::size_t> towers{};
    std::array<JPH::BodyID,2> glass{};
    std::size_t missingTrees=0, bareTrees=0;

    // A stripped tree keeps only the shortened trunk drawn in the ruins mesh.
    void survivingPosts(const fire::Cell& damage, std::vector<gen::ColliderPost>& out) const {
        for (auto p : posts) {
            if (damage.missing(p.base) || damage.cut(p.base,1.45f)) continue;
            for (const auto& t : damage.trees)
                if (p.base==t.base) { p.height=t.height+.2f; break; }
            out.push_back(p);
        }
    }

    std::vector<glm::vec3> ground{};
    std::vector<JPH::BodyID> surface{};
    std::unordered_map<std::size_t,std::vector<JPH::BodyID>> rubble{};
    struct Debris { std::size_t cuts=0; std::vector<JPH::BodyID> bodies; };
    std::unordered_map<std::size_t,Debris> debris{};
    struct Remains { fire::Stage stage; std::vector<JPH::BodyID> bodies; };
    std::unordered_map<std::size_t,Remains> shells{};
};
