#include "anim/animator.hpp"
#include "anim/knife_pose.hpp"

#include "mesh.hpp"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

namespace anim {

namespace {

                                                                  
constexpr float kTakeOff = 0.3f, kLandFrom = 0.5f;
constexpr float kLeapSpeed = 5.0f;                                                  
constexpr float kLandTime = 0.2f;
constexpr float kAimPose = 0.3f;                      

float smooth(float x) {
    x = std::clamp(x, 0.0f, 1.0f);
    return x * x * (3.0f - 2.0f * x);
}

}              

Animator::Animator(const Rig& rig)
    : rig_(&rig),
      idleClip_(rig.clip("Idle")),
      walkClip_(rig.clip("Walking")),
      runClip_(rig.clip("Running")),
      jumpClip_(rig.clip("Jump")),
      leapClip_(rig.clip("Leap")),
      aimClip_(rig.clip("Aim")),
      downClip_(rig.clip("Death")),
      upFrontClip_(rig.clip("GetUpFront")),
      sitClip_(rig.clip("Sit")),
      getInClip_(rig.clip("GetIn")),
      reachClip_(rig.clip("Reach")),
      handNode_(std::max(rig.node("Hand.R"), 0)),
      hipNode_(std::max(rig.node("Hips"), 0)),
      jawNode_(rig.node("Jaw")), chestNode_(rig.node("Chest")), headNode_(rig.node("Head")),
      armNodes_{rig.node("UpperArm.L"), rig.node("LowerArm.L"), rig.node("UpperArm.R"), rig.node("LowerArm.R")} {
    const int shoulder = rig.node("Shoulder.R");
    armMask_ = shoulder >= 0 ? subtreeMask(rig, shoulder) : std::vector<float>(rig.nodes.size(), 0.0f);
    pose_ = from_ = evaluate();
}

void Animator::enter(Loco s, float fade) {
    if (s == state_) return;
    from_ = pose_;                                         
    state_ = s;
    time_ = 0.0f;
    fade_ = 0.0f;
    fadeLen_ = fade;
}

void Animator::takeOver(const Pose& pose) {
    pose_ = from_ = pose;
    state_ = Loco::Down;
    time_ = 0.0f;
    fade_ = 0.0f;
    fadeLen_ = 1e3f;                                                               
}

void Animator::update(const MotionInput& in, float dt) {
    time_ += dt;
    air_ = in.onGround ? 0.0f : air_ + dt;
    const bool moving = in.speed > (state_ == Loco::Move ? 0.25f : 0.4f);
    const bool grounded = state_ == Loco::Idle || state_ == Loco::Move;
    const bool overridden = state_ == Loco::Down || state_ == Loco::GetUp || state_ == Loco::GetUpFront ||
                            state_ == Loco::Sit || state_ == Loco::GetIn || state_ == Loco::Reach;
    actPhase_ = std::clamp(in.phase, 0.0f, 1.0f);
    steer_ = std::clamp(in.steer, -1.0f, 1.0f);
    if (in.act == Act::Down) enter(Loco::Down, 0.15f);
    else if (in.act == Act::Sit) enter(Loco::Sit, 0.15f);
    else if (in.act == Act::GetIn) enter(Loco::GetIn, 0.12f);
    else if (in.act == Act::Reach) enter(Loco::Reach, 0.15f);
    else if (in.act == Act::GetUp) enter(Loco::GetUp, 0.3f);
    else if (in.act == Act::GetUpFront) enter(Loco::GetUpFront, 0.3f);
    else if (overridden) enter(moving ? Loco::Move : Loco::Idle, 0.3f);
    else if (grounded && !in.onGround && in.verticalSpeed > 1.0f) enter(Loco::Jump, 0.1f);
    else if ((state_ == Loco::Jump && in.onGround && time_ > 0.15f) || (state_ == Loco::Fall && in.onGround))
        enter(Loco::Land, 0.08f), ++footfalls_;
    else if (grounded && air_ > kCoyote) enter(Loco::Fall, 0.25f);
    else if (state_ == Loco::Idle && moving) enter(Loco::Move, 0.25f);
    else if (state_ == Loco::Move && !moving) enter(Loco::Idle, 0.3f);
    else if (state_ == Loco::Jump && time_ > kTakeOff) enter(Loco::Fall, 0.15f);
    else if (state_ == Loco::Land && time_ > kLandTime) enter(moving ? Loco::Move : Loco::Idle, 0.2f);
                                                                                          
    const float leap = std::clamp(0.5f - in.verticalSpeed / (2.0f * kLeapSpeed), 0.0f, 1.0f);
    leap_ = state_ == Loco::Fall && time_ == 0.0f ? leap : leap_ + (leap - leap_) * (1.0f - std::exp(-10.0f * dt));

                                                                            
    run_ += (smooth((in.speed - 2.0f) / 2.5f) - run_) * (1.0f - std::exp(-8.0f * dt));
    if (walkClip_ >= 0 && runClip_ >= 0) {
        const float matched = glm::mix(kWalkSpeed, kRunSpeed, run_);
        const float rate = std::clamp(in.speed / matched, 0.5f, 1.8f);
        const float duration = glm::mix(rig_->clips[std::size_t(walkClip_)].duration,
                                        rig_->clips[std::size_t(runClip_)].duration, run_);
        const float was = phase_;
        phase_ = std::fmod(phase_ + dt * rate / std::max(duration, 0.1f), 1.0f);
                                                                    
        if (state_ == Loco::Move && in.onGround && (phase_ < was || (was < 0.5f && phase_ >= 0.5f))) ++footfalls_;
    }
    arms_ = in.arms;
    kick_ = in.weaponKick;
    pitch_ = in.weaponPitch;
    slash_ = in.weaponSlash;
    punch_ = in.punch;
    knife_ = in.weaponKnife;
    heavy_ = in.weaponHeavy ? 1.0f : 0.0f;
    aim_ += ((arms_ == Arms::Aiming ? 1.0f : 0.0f) - aim_) * (1.0f - std::exp(-12.0f * dt));
    const float lean = std::clamp(in.turnRate * in.speed * 0.04f, -0.25f, 0.25f);
    lean_ += (lean - lean_) * (1.0f - std::exp(-6.0f * dt));

    const float response=1.f-std::exp(-8.f*dt);
    const float change=(in.speed-lastSpeed_)/std::max(dt,.001f);
    lastSpeed_=in.speed;
    const bool free=state_==Loco::Move || state_==Loco::Idle;
    lookTurn_+=((free ? std::clamp(in.turnRate*.095f,-.41f,.41f) : 0.f)-lookTurn_)*response;
    drive_+=((free ? std::clamp(change*.012f,-.095f,.13f) : 0.f)-drive_)*response;

    fade_ = std::min(fade_ + dt / std::max(fadeLen_, 1e-3f), 1.0f);
    pose_ = from_;
    blend(pose_, evaluate(), smooth(fade_));
}

Pose Animator::evaluate() const {
    Pose p = restPose(*rig_);
    const auto clip = [&](int c) -> const Clip* { return c >= 0 ? &rig_->clips[std::size_t(c)] : nullptr; };
    switch (state_) {
        case Loco::Idle:
            if (const Clip* c = clip(idleClip_)) sample(*c, time_, true, p);
            break;
        case Loco::Move: {
            const Clip *w = clip(walkClip_), *r = clip(runClip_);
            if (w) sample(*w, phase_ * w->duration, true, p);
            if (r) {
                Pose q = restPose(*rig_);
                sample(*r, phase_ * r->duration, true, q);
                blend(p, q, run_);
            }
            break;
        }
        case Loco::Jump:
            if (const Clip* c = clip(jumpClip_)) sample(*c, std::min(time_, kTakeOff), false, p);
            break;
        case Loco::Fall:
            if (const Clip* c = clip(leapClip_)) sample(*c, leap_, false, p);
            break;
        case Loco::Land:
            if (const Clip* c = clip(jumpClip_)) sample(*c, kLandFrom + time_, false, p);
            break;
        case Loco::Down:
            if (const Clip* c = clip(downClip_)) sample(*c, std::min(time_, c->duration), false, p);
            break;
        case Loco::GetUp:                                         
            if (const Clip* c = clip(downClip_)) sample(*c, std::max(c->duration - 1.3f * time_, 0.0f), false, p);
            break;
        case Loco::GetUpFront:
            if (const Clip* c = clip(upFrontClip_)) sample(*c, time_, false, p);
            break;
        case Loco::Sit:
            if (const Clip* c = clip(sitClip_)) sample(*c, 0.0f, false, p);
            break;
        case Loco::GetIn:
            if (const Clip* c = clip(getInClip_)) sample(*c, actPhase_ * c->duration, false, p);
            break;
        case Loco::Reach:
            if (const Clip* c = clip(reachClip_)) sample(*c, actPhase_ * c->duration, false, p);
            break;
    }
    if (std::max(aim_, punch_) > 0.001f)
        if (const Clip* c = clip(aimClip_)) {
            Pose arm = restPose(*rig_);
            sample(*c, kAimPose, false, arm);
            blend(p, arm, std::max(aim_, punch_), armMask_);
        }
                                                                                             
                                     
    const auto turn = [&](int node, float angle, glm::vec3 axis) {
        if (node >= 0 && angle != 0.0f) p[std::size_t(node)].r = glm::angleAxis(angle, axis) * p[std::size_t(node)].r;
    };
    if (state_==Loco::Move || state_==Loco::Idle) {
        const float free=1.f-aim_;
        turn(headNode_,-.73f*lookTurn_*free,{0,1,0});
        turn(chestNode_,-.27f*lookTurn_*free,{0,1,0});
        turn(chestNode_,-drive_*free,{1,0,0});
        turn(headNode_,.6f*drive_*free,{1,0,0});
    }
    turn(chestNode_, .28f * punch_, {0, 1, 0});
    turn(armNodes_[1], .75f * punch_, {1, 0, 0});
    const float slash = knife_ ? knifePose(slash_).pitch : 0.0f;
    turn(headNode_,.47f*pitch_*aim_,{1,0,0});
    turn(armNodes_[2], pitch_*aim_ + kick_ + .75f * slash - .28f * heavy_ * aim_, {1, 0, 0});
    turn(armNodes_[2], knife_ ? knifePose(slash_).roll : 0.0f, {0, 0, 1});
    turn(armNodes_[0], 1.1f * heavy_ * aim_, {1, 0, 0});
    turn(armNodes_[1], .7f * heavy_ * aim_, {1, 0, 0});
    turn(jawNode_, -0.32f * talk_.jaw, {1, 0, 0});
    if (state_ == Loco::Sit) {                                                                  
        turn(armNodes_[0], 0.3f * steer_, {1, 0, 0});
        turn(armNodes_[2], -0.3f * steer_, {1, 0, 0});
    }
    for (int side = 0; side < 2; ++side) {
        const float g = side == 0 ? talk_.left : talk_.right, out = side == 0 ? -1.0f : 1.0f;
        turn(armNodes_[side * 2], 0.35f * g, {1, 0, 0});
        turn(armNodes_[side * 2], out * 0.25f * g, {0, 0, 1});
        turn(armNodes_[side * 2 + 1], 1.3f * g, {1, 0, 0});
    }
    return p;
}

void Animator::setTalk(const Talk& t) { talk_ = t; }

void Animator::skin(float yaw, std::vector<glm::mat4>& out) const {
    const glm::mat4 model = glm::rotate(glm::mat4(1.0f), -yaw, glm::vec3(0, 1, 0)) *
                            glm::rotate(glm::mat4(1.0f), -lean_, glm::vec3(0, 0, 1));
    const std::vector<glm::mat4> g = globals(*rig_, pose_);
    skinMatrices(*rig_, g, model, out);
                                                                                          
    const glm::vec3 hand(g[std::size_t(handNode_)][3]);
    const glm::vec3 hip(g[std::size_t(hipNode_)][3]);
    glm::mat4 item;
    if (arms_ == Arms::Holstered)
        item = glm::translate(model, hip + glm::vec3(0.24f, -0.08f, 0.0f)) *
               glm::rotate(glm::mat4(1.0f), -1.5708f, glm::vec3(1, 0, 0));
    else
        item = glm::translate(model, hand) *
               glm::rotate(glm::mat4(1.0f), knife_ ? .65f + knifePose(slash_).pitch : pitch_*aim_ + kick_ - 0.6f * (1.0f - aim_) - .16f * heavy_ * aim_, glm::vec3(1, 0, 0)) *
               glm::rotate(glm::mat4(1.0f), knife_ ? knifePose(slash_).roll : 0.0f, glm::vec3(0, 0, 1));
    out.push_back(item);
}

std::vector<SkinVertex> Animator::itemMesh(int joint) {
    std::vector<Vertex> v;
    MeshBuilder m(v);
    m.surface = Surface{Material::Rubber};
    m.box({0.0f, -0.06f, 0.02f}, {0.018f, 0.06f, 0.03f});         
    m.surface = Surface{Material::Aluminum, glm::vec3(0.35f)};
    m.box({0.0f, 0.01f, -0.06f}, {0.02f, 0.025f, 0.11f});                                
    std::vector<SkinVertex> out;
    for (const Vertex& x : v) {
        SkinVertex s;
        s.pos = x.pos;
        s.normal = x.normal;
        s.color = x.color;
        s.material = Material(x.material);
        s.joints = glm::u8vec4(std::uint8_t(joint), 0, 0, 0);
        out.push_back(s);
    }
    return out;
}

}                   
