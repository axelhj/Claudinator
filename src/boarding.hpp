// Getting into and out of a car (pure, unit-tested), all in the car's frame (gen::carCabin;
// the driver's door is on +x):
// - In: walk round the car (by its corners, never through it) to stand beside the driver's
//   door, by its back edge, facing the car; reach for the handle and swing the door open
//   (Reach); a traffic car's driver is pulled out first (their GetIn backwards, from the seat
//   to out past the door), then they walk off (Crowd::stepOut); step in to the seat (GetIn)
//   and pull the door shut (Sit). Seated, the car is driven.
// - Out: the door opens, GetIn backwards to beside the door, the door shuts behind; then the
//   player walks off.
// A person here is a pose to draw: its origin (the feet, or the cushion when sitting) and yaw
// (about y: 0 faces -z as the rig does, pi/2 faces -x, pi faces +z) in the car's frame, and the
// Animator's input.
#pragma once

#include "anim/animator.hpp"
#include "gen/plants.hpp"

#include <glm/glm.hpp>

#include <optional>
#include <vector>

namespace boarding {

enum class Stage { Walk, Open, PullOut, In, Shut, Seated, OpenOut, Out, ShutOut, Done };

struct Person {
    glm::vec3 at{0.0f};
    float yaw = 0.0f;
    anim::Act act = anim::Act::None;
    float phase = 0.0f, speed = 0.0f;
};

inline constexpr float kWalk = 1.9f;                           // m/s round to the door
inline constexpr float kOpen = 0.45f, kStep = 0.8f, kShut = 0.35f, kPull = 0.8f;  // s

class Sequence {
public:
    // Getting in from `from` (the feet, in the car's frame); `jack`: a driver is pulled out.
    static Sequence in(gen::Model m, glm::vec3 from, bool jack);
    static Sequence out(gen::Model m);
    // Sitting at the wheel (a car driven since before, or once in).
    static Sequence seated(gen::Model m);

    void update(float dt);
    Stage stage() const { return stage_; }
    bool seated() const { return stage_ == Stage::Seated; }
    bool done() const { return stage_ == Stage::Done; }
    float door() const;  // the driver's door: 0 shut .. 1 open
    Person player() const;
    // The driver being pulled out (during PullOut), else none.
    std::optional<Person> driver() const;
    // True once, when the pulled-out driver is clear of the car: where they stand, facing away.
    std::optional<Person> takeDriverOut();
    // Where one stands beside the door (feet), facing the car (yaw pi/2).
    glm::vec3 standing() const { return stand_; }
    // The pulled-out driver's place, past the open door, facing away (yaw -pi/2).
    glm::vec3 pulledTo() const { return pulled_; }

private:
    explicit Sequence(gen::Model m);
    void next();
    float span() const;  // s the current stage lasts

    Stage stage_ = Stage::Seated;
    float t_ = 0.0f;
    bool jack_ = false, handed_ = false, pending_ = false;
    std::vector<glm::vec3> path_;  // the walk, ending at stand_
    float pathLength_ = 0.0f;
    glm::vec3 stand_{0.0f}, seat_{0.0f}, pulled_{0.0f};
};

}  // namespace boarding
