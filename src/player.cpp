#include "player.hpp"
#include "hedge_contact.hpp"
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/CollideShape.h>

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
    swimming_ = false;
    swimDistance_ = 0.0f;
    character_->SetLinearVelocity(toJolt(velocity));
    wish_ = {velocity.x, 0.0f, velocity.z};
}

void Player::sweep(float dt) {
    JPH::PhysicsSystem& system = world_.system();
    character_->Update(dt, kGravity, system.GetDefaultBroadPhaseLayerFilter(layers::kPlayer),
                       system.GetDefaultLayerFilter(layers::kPlayer), {}, {}, world_.temp());
}

void Player::travel(glm::vec3 velocity, float dt) {
    previous_ = position();
    launch(velocity);
    sweep(dt);
}

void Player::step(const PlayerInput& in, float dt, std::optional<double> surface) {
    previous_ = position();
    const bool grounded = onGround();
    const double immersion = surface ? *surface - previous_.y : 0.;
    swimming_ = immersion >= (swimming_ ? .9 : 1.1);
    const float speed = swimming_ ? (in.walk ? 1.f : in.sprint ? kFastSwimSpeed : kSwimSpeed)
                                  : (in.walk ? kWalkSpeed : in.sprint ? kSprintSpeed : kRunSpeed);
    const auto move = swimming_ ? in.move / std::max(1.f, glm::length(in.move)) : in.move;
    const glm::vec3 target(move.x * speed, 0.0f, move.y * speed);
    const float accel = swimming_ ? 4.5f : grounded ? kAccel : kAirAccel;
    wish_ += (target - wish_) * (1.0f - std::exp(-accel * dt));
    JPH::AllHitCollisionCollector<JPH::CollideShapeCollector> hits;
    world_.system().GetNarrowPhaseQuery().CollideShape(
        character_->GetShape(),JPH::Vec3::sReplicate(1.f),character_->GetCenterOfMassTransform(),
        {},toJoltPos(previous_),hits,JPH::SpecifiedBroadPhaseLayerFilter(JPH::BroadPhaseLayer(0)),
        JPH::SpecifiedObjectLayerFilter(layers::kHedge));
    HedgeContact contact;
    for (const auto& hit:hits.mHits)
        contact.press(-toGlm(hit.mPenetrationAxis.NormalizedOr(JPH::Vec3::sZero())),hit.mPenetrationDepth,wish_,true);
    wish_+=contact.acceleration*dt;

                                                                                        
    if (in.face || glm::length(target) > 0.1f) {
        const float want = in.face ? in.faceYaw : std::atan2(target.x, -target.z);
        const float d = wrapAngle(want - yaw_);
        yaw_ = wrapAngle(yaw_ + std::clamp(d, -kTurnRate * dt, kTurnRate * dt));
    }

    if (swimming_) {
        // Critically damp a floating capsule towards its waterline. Limit
        // inherited momentum so a fall cannot drive the player to the bed.
        constexpr float rate = 14.f;
        const float rise = float(immersion) - kSwimDepth;
        const float vy = std::clamp(velocity().y, -2.f, 3.f);
        const float lift = vy + rate * (rate * rise - 2.f * vy) * dt;
        wish_ *= kFastSwimSpeed / std::max(kFastSwimSpeed, glm::length(wish_));
        character_->SetLinearVelocity(toJolt(wish_) + JPH::Vec3(0, std::clamp(lift, -2.f, 4.f), 0));
        sweep(dt);
        const auto delta = position() - previous_;
        swimDistance_ += float(glm::length(glm::dvec2(delta.x,delta.z)));
        return;
    }
    swimDistance_ = 0.0f;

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
