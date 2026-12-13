// A character's animation (pure, unit-tested): a locomotion state machine with crossfades and
// an upper-body layer, evaluated on an anim::Rig.
//   Idle <-> Move (walk and run blended by speed, playback rate matched to the ground speed,
//   one shared stride phase), Jump (take-off) -> Fall (the Leap clip: a lunge through the air,
//   its phase from the vertical speed: rising, the top, coming down) -> Land (on the front
//   foot) -> Idle / Move;
//   walking off a ledge falls after kCoyote seconds. A change of state crossfades from a
//   snapshot of the pose at that moment. Turning leans the body into the turn.
//   Arms: the item (a pistol stand-in) is holstered at the right hip, held in the right hand,
//   or aimed: the right arm (Shoulder.R and below) blends to the Aim clip's arm-out pose.
//   Down (knocked over: the Death clip, held at its end), GetUp (the same clip backwards: up
//   from the back) and GetUpFront (crawling up from lying face down) override the rest while
//   MotionInput::act asks for them. takeOver() starts from a pose given from outside (a
//   ragdoll's), so getting up crossfades from wherever the body came to lie.
//   Talking (setTalk, a mission giver) opens the jaw and raises either forearm in a stiff
//   presenter's gesture, over whatever else plays.
//   Cars: Sit (at the wheel, the hands turning with MotionInput::steer), GetIn (from standing
//   to sitting at MotionInput::phase 0..1; getting out runs it back) and Reach (a hand to a
//   door handle, at phase) override the rest while asked for (boarding.hpp).
// The item is one extra joint after the rig's, so it is drawn with the character.
#pragma once

#include "anim/rig.hpp"

#include <cstdint>
#include <vector>

namespace anim {

enum class Loco : std::uint8_t { Idle, Move, Jump, Fall, Land, Down, GetUp, GetUpFront, Sit, GetIn, Reach };
enum class Act : std::uint8_t { None, Down, GetUp, GetUpFront, Sit, GetIn, Reach };
enum class Arms : std::uint8_t { Holstered, Equipped, Aiming };

struct Talk {
    float jaw = 0.0f;                 // 0 shut .. 1 wide open
    float left = 0.0f, right = 0.0f;  // each forearm, 0 hanging .. 1 raised to the front
};

struct MotionInput {
    float speed = 0.0f;          // horizontal m/s
    float verticalSpeed = 0.0f;  // m/s, + up
    float turnRate = 0.0f;       // rad/s, + toward +x (Camera's yaw)
    bool onGround = true;
    Arms arms = Arms::Holstered;
    Act act = Act::None;
    float phase = 0.0f;  // GetIn and Reach: 0..1 through the clip
    float weaponKick = 0.0f, weaponSlash = 1.0f;
    bool weaponHeavy = false, weaponKnife = false;
    float steer = 0.0f;  // Sit: the wheel, -1 full left .. 1 full right
};

class Animator {
public:
    static constexpr float kWalkSpeed = 1.6f, kRunSpeed = 4.5f;  // ground speed of each clip
    static constexpr float kCoyote = 0.2f;  // s off the ground before falling

    explicit Animator(const Rig& rig);
    void update(const MotionInput& in, float dt);
    void setTalk(const Talk& t);  // from the next update
    // Lies as `pose` (state Down) until the next act.
    void takeOver(const Pose& pose);
    // Joint matrices relative to the feet (the rig's joints, then the item), turned to `yaw`.
    void skin(float yaw, std::vector<glm::mat4>& out) const;
    int joints() const { return int(rig_->joints.size()) + 1; }
    // The item mesh, bound to joint `joint` (= the rig's joint count).
    static std::vector<SkinVertex> itemMesh(int joint);

    Loco state() const { return state_; }
    // Heel strikes and landings so far (a running count: footsteps play where it moves on).
    int footfalls() const { return footfalls_; }
    float runWeight() const { return run_; }
    float aimWeight() const { return aim_; }
    const Pose& pose() const { return pose_; }

private:
    void enter(Loco s, float fade);
    Pose evaluate() const;

    const Rig* rig_;
    int idleClip_, walkClip_, runClip_, jumpClip_, leapClip_, aimClip_, downClip_, upFrontClip_;
    int sitClip_, getInClip_, reachClip_;
    float actPhase_ = 0.0f, steer_ = 0.0f;
    int handNode_, hipNode_, jawNode_;
    int armNodes_[4];  // UpperArm.L, LowerArm.L, UpperArm.R, LowerArm.R (-1 if missing)
    Talk talk_;
    std::vector<float> armMask_;
    Loco state_ = Loco::Idle;
    float time_ = 0.0f, phase_ = 0.0f, air_ = 0.0f, run_ = 0.0f;
    float leap_ = 0.0f;  // the lunge's phase in the air (0 rising .. 0.5 top .. 1 coming down)
    float fade_ = 1.0f, fadeLen_ = 0.2f;
    Pose from_, pose_;
    Arms arms_ = Arms::Holstered;
    bool knife_ = false;
    float aim_ = 0.0f, lean_ = 0.0f, kick_ = 0.0f, slash_ = 1.0f, heavy_ = 0.0f;
    int footfalls_ = 0;
};

}  // namespace anim
