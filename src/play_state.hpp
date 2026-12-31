#pragma once

#include "battle_contact.hpp"
#include "fire.hpp"
#include "gen/interior.hpp"
#include "physics.hpp"
#include "traffic/lanes.hpp"
#include "window_jump.hpp"
#include "weapons.hpp"

#include <algorithm>
#include <array>

namespace play_state {

// Live audio and replay read the same shots independently. A reader
// returning after a long pause only needs the most recent events.
class ShotLog {
public:
    struct Shot { weapons::Id id; glm::dvec3 at; bool hatch; };
    void add(weapons::Id id,glm::dvec3 at,bool hatch=false) {
        shots_[count_++%capacity]={id,at,hatch};
    }
    int count() const { return count_; }
    const Shot& last() const { return shots_[(count_-1)%capacity]; }
    bool bomb(int shot) const {
        return shot>std::max(0,count_-capacity) && shot<=count_ && shots_[(shot-1)%capacity].hatch;
    }
    void read(int& cursor,auto&& emit) const {
        cursor=std::clamp(cursor,std::max(0,count_-capacity),count_);
        while (cursor<count_) emit(shots_[cursor++%capacity]);
    }
private:
    static constexpr int capacity=32;
    std::array<Shot,capacity> shots_{};
    int count_=0;
};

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
