// A pedestrian (pure): walks the sidewalk graph (crowd/sidewalks.hpp) keeping right, and
//   Walk     along walkways and corner links at its own pace;
//   Wait     at a crossing while a car is coming (or on it), up to kPatience;
//   Dodge    steps aside off its line when a car will pass close;
//   Flee     runs from a fast car coming at it, a gun aimed at it, or someone knocked down;
//   Down     knocked over (by a car, or knock()): thrown, then lying - for kDownTime, or while
//            lie() says where a ragdoll has it;
//   GetUp    stands up again (standUp() after a ragdoll: from the back or crawling up);
//   CarryOn  walks back to the nearest walkway, then Walk.
// Positions are world xz; `blocked` says where it cannot step (a building). Cars are solid: a
// walker in a car's box is moved out of it, round the car to the side of its way it is on
// (walking), else out of the nearest face, so a slow car shoves people and they walk round
// a stopped one.
#pragma once

#include "anim/animator.hpp"
#include "rng.hpp"
#include "traffic/lanes.hpp"
#include "traffic/obstacle.hpp"

#include <glm/glm.hpp>

#include <cstdint>
#include <functional>
#include <vector>

namespace crowd {

enum class WalkerState : std::uint8_t { Walk, Wait, Dodge, Flee, Down, GetUp, CarryOn, Pursue };

struct Threats {
    const std::vector<traffic::Obstacle>* cars = nullptr;  // with velocities
    glm::vec2 player{1e9f};
    glm::vec2 aim{0.0f};          // unit, where the player aims; zero = not aiming
    glm::vec2 pursuit{1e9f};
    float pursuitStop = 0.0f;
    glm::vec2 alarm{1e9f};        // someone knocked down there this frame
    float y = 0.0f;               // the walker's height (cars on another level don't count)
    std::function<bool(glm::vec2)> blocked;
};

class Walker {
public:
    static constexpr float kPatience = 12.0f, kFleeTime = 4.0f, kDownTime = 3.0f, kGetUpTime = 1.4f;
    static constexpr float kGetUpFrontTime = 2.0f;
    static constexpr float kRunSpeed = 4.2f;

    Walker(const traffic::Lanes& walks, int lane, double s, std::uint64_t seed);
    void update(const Threats& t, float dt);
    void fleeFrom(glm::vec2 threat);
    // Out of any car's box (after update; see above).
    void keepOutOfCars(const Threats& t);
    // Knocked over now, thrown with `vel` (a shot, a shove from a sprinting player).
    void knock(glm::vec2 vel);
    // Lying at `pos` (a ragdoll has the body): stays Down.
    void lie(glm::vec2 pos);
    // Gets up at `pos` facing `yaw`, from lying face down if `front`.
    void standUp(glm::vec2 pos, float yaw, bool front);
    // Steps out of a car at `pos` facing `yaw` and walks to the nearest walkway.
    void stepOut(glm::vec2 pos, float yaw);
    // Pushed aside by `d` metres (someone in the way): eases back to its line.
    void shove(glm::vec2 d);
    bool down() const { return state_ == WalkerState::Down || state_ == WalkerState::GetUp; }

    WalkerState state() const { return state_; }
    glm::vec2 pos() const { return pos_; }
    int lane() const { return lane_; }
    float yaw() const { return yaw_; }  // Camera's yaw convention (0 = facing -z)
    glm::vec2 velocity() const { return vel_; }
    bool knockedThisFrame() const { return knocked_; }
    anim::MotionInput motion() const;

private:
    void walk(const Threats& t, float dt);
    void moveFree(glm::vec2 dir, float speed, const Threats& t, float dt);
    // A car on segment ab, or there within `seconds`.
    bool carComing(glm::vec2 a, glm::vec2 b, float seconds, const Threats& t) const;
    // Whether a car at least `minSpeed` fast will pass within `margin` of its side of us within `seconds`.
    bool inPath(const Threats& t, float minSpeed, float margin, float seconds, glm::vec2* from = nullptr) const;
    const traffic::Obstacle* hitBy(const Threats& t) const;
    glm::vec2 graphPos() const;
    void enter(WalkerState s) { state_ = s, timer_ = 0.0f; }

    const traffic::Lanes* walks_;
    int lane_, choice_ = -1;  // choice_: the link chosen at the walkway's end
    double s_;
    Rng rng_;
    float pace_, side_;  // m/s; metres right of the walkway's middle
    WalkerState state_ = WalkerState::Walk;
    float timer_ = 0.0f, dodge_ = 0.0f;
    glm::vec2 pos_{0.0f}, vel_{0.0f}, away_{0.0f}, offset_{0.0f};
    float yaw_ = 0.0f;
    bool knocked_ = false, front_ = false;
};

}  // namespace crowd
