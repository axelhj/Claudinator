#include "player.hpp"

#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace phys {

namespace {

constexpr float kHalfCylinder = Player::kHeight * 0.5f - Player::kRadius;
constexpr float kAccel = 12.0f;                                                              
constexpr float kAirAccel = 1.5f;                        
const JPH::Vec3 kGravity(0.0f, -9.81f, 0.0f);

float wrapAngle(float a) {
    constexpr float tau = 2.0f * std::numbers::pi_v<float>;
    return a - tau * std::floor((a + std::numbers::pi_v<float>) / tau);
}

}              

Player::Player(World& world, glm::dvec3 feet) : world_(world), previous_(feet) {
    JPH::CharacterVirtualSettings s;
                                                                 
    s.mShape = JPH::RotatedTranslatedShapeSettings(
                   JPH::Vec3(0.0f, kHeight * 0.5f, 0.0f), JPH::Quat::sIdentity(),
                   new JPH::CapsuleShape(kHalfCylinder, kRadius))
                   .Create()
                   .Get();
    s.mMaxSlopeAngle = JPH::DegreesToRadians(kMaxSlope);
    s.mSupportingVolume = JPH::Plane(JPH::Vec3::sAxisY(), -kRadius);                                  
    s.mEnhancedInternalEdgeRemoval = true;                                                     
    character_ = new JPH::CharacterVirtual(&s, toJoltPos(feet), JPH::Quat::sIdentity(), 0,
                                           &world.system());
    character_->SetListener(this);
}

Player::~Player() = default;

// Let the capsule slide along panels without pushing over the sleeping bodies.
void Player::OnContactAdded(const JPH::CharacterVirtual*,const JPH::BodyID& id,const JPH::SubShapeID&,
                            JPH::RVec3Arg,JPH::Vec3Arg,JPH::CharacterContactSettings& settings) {
    if ((world_.userData(id)&tag::kKind)==tag::kFence) settings.mCanReceiveImpulses=false;
}

glm::dvec3 Player::position() const { return fromJoltPos(character_->GetPosition()); }
glm::vec3 Player::velocity() const { return toGlm(character_->GetLinearVelocity()); }
bool Player::onGround() const {
    return character_->GetGroundState() == JPH::CharacterVirtual::EGroundState::OnGround;
}

void Player::teleport(glm::dvec3 feet, glm::vec3 velocity) {
    character_->SetPosition(toJoltPos(feet));
    previous_ = feet;
    launch(velocity);
}

void Player::launch(glm::vec3 velocity) {
    character_->SetLinearVelocity(toJolt(velocity));
    wish_ = {velocity.x, 0.0f, velocity.z};
}

void Player::step(const PlayerInput& in, float dt) {
    previous_ = position();
    const float speed = in.walk ? kWalkSpeed : in.sprint ? kSprintSpeed : kRunSpeed;
    const glm::vec3 target(in.move.x * speed, 0.0f, in.move.y * speed);
    const bool grounded = onGround();
    wish_ += (target - wish_) * (1.0f - std::exp(-(grounded ? kAccel : kAirAccel) * dt));

                                                                                        
    if (in.face || glm::length(target) > 0.1f) {
        const float want = in.face ? in.faceYaw : std::atan2(target.x, -target.z);
        const float d = wrapAngle(want - yaw_);
        yaw_ = wrapAngle(yaw_ + std::clamp(d, -kTurnRate * dt, kTurnRate * dt));
    }

    character_->UpdateGroundVelocity();
    const JPH::Vec3 vertical(0.0f, character_->GetLinearVelocity().GetY(), 0.0f);
    const JPH::Vec3 ground = character_->GetGroundVelocity();
    JPH::Vec3 v;
    if (grounded && vertical.GetY() - ground.GetY() < 0.1f) {
        v = ground;
        if (in.jump) v += JPH::Vec3(0.0f, kJumpSpeed, 0.0f);
    } else {
        v = vertical;
    }
    v += kGravity * dt;
                                                        
    v += character_->CancelVelocityTowardsSteepSlopes(toJolt(wish_));
    character_->SetLinearVelocity(v);

    JPH::CharacterVirtual::ExtendedUpdateSettings settings;
    settings.mWalkStairsStepUp = JPH::Vec3(0.0f, kStepUp, 0.0f);
    settings.mStickToFloorStepDown = JPH::Vec3(0.0f, -0.5f, 0.0f);
    JPH::PhysicsSystem& system = world_.system();
    character_->ExtendedUpdate(dt, kGravity, settings,
                               system.GetDefaultBroadPhaseLayerFilter(layers::kPlayer),
                               system.GetDefaultLayerFilter(layers::kPlayer), {}, {},
                               world_.temp());
}

}                   
