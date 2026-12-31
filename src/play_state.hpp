#pragma once

#include "battle_contact.hpp"
#include "fire.hpp"
#include "gen/interior.hpp"
#include "physics.hpp"
#include "traffic/lanes.hpp"
#include "window_jump.hpp"

namespace play_state {

struct PreparedBlast {
    struct Site {
        grid::CellCoord cell;
        std::vector<gen::Placement> buildings;
        std::vector<fire::Trunk> trees;
    };
    glm::dvec2 at{};
    double height=0.;
    glm::vec2 slope{};
    std::vector<Site> sites;
};

struct ActiveInterior {
    gen::InteriorPlan plan;
    std::vector<JPH::BodyID> replaced;
    std::vector<JPH::BodyID> bodies;
    grid::CellCoord cell;
    int floor = 0;
    std::optional<WindowJump> jump{};
};

struct Climb {
    battle::Dugout pit;
    glm::vec3 start;
    bool up=false;
    float elapsed=0;
};

struct SittingPose {
    std::vector<glm::mat4> nodes;
    float crown = 0.0f;
};

struct GraphWindow {
    glm::ivec2 cell;
    traffic::Lanes lanes, walks;
};

}
