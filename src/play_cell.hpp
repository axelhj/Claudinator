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
    std::size_t missingTrees=0;
    std::vector<glm::vec3> ground{};
    std::vector<JPH::BodyID> surface{};
    std::unordered_map<std::size_t,std::vector<JPH::BodyID>> rubble{};
    std::unordered_map<std::size_t,std::vector<JPH::BodyID>> shells{};
};
