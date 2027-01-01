#include "vehicle.hpp"
#include <Jolt/Physics/Constraints/PointConstraint.h>

namespace phys {
namespace {
constexpr double fifthWheel = 1.65, kingpin = 5.55;
glm::dvec3 forward(double yaw) { return {std::sin(yaw),0.,std::cos(yaw)}; }
}

void Vehicle::hitch(glm::dvec3 at,float yaw) {
    const auto d = forward(yaw);
    trailer_ = std::make_unique<Vehicle>(world_,gen::carSpec(gen::Model::FreightTrailer),
                                         at - d*(fifthWheel+kingpin),yaw);
    const auto p = at - d*fifthWheel + glm::dvec3(0,1.22,0);
    JPH::PointConstraintSettings joint;
    joint.mSpace=JPH::EConstraintSpace::WorldSpace;
    joint.mPoint1=joint.mPoint2=JPH::RVec3(p.x,p.y,p.z);
    const auto& bodies=world_.system().GetBodyLockInterfaceNoLock();
    hitch_=joint.Create(*bodies.TryGetBody(body_),*bodies.TryGetBody(trailer_->body_));
    world_.system().AddConstraint(hitch_);
}

// Recreate constraints in the new physics world. Copy only dynamic state,
// never references to bodies, tyre settings or contact pairs in the old one.
void Vehicle::resume(const Vehicle& old) {
    auto& dst=world_.bodies();
    const auto& src=old.world_.bodies();
    dst.SetPositionAndRotation(body_,src.GetPosition(old.body_),src.GetRotation(old.body_),JPH::EActivation::Activate);
    dst.SetLinearAndAngularVelocity(body_,src.GetLinearVelocity(old.body_),src.GetAngularVelocity(old.body_));
    prev_=old.prev_;
    cur_=old.cur_;
    firstFrame_=old.firstFrame_;
    for (JPH::uint i=0;i<4;++i) {
        if (old.flat_[i]) puncture(int(i));
        auto& next=*constraint_->GetWheel(i);
        const auto& before=*old.constraint_->GetWheel(i);
        next.SetAngularVelocity(before.GetAngularVelocity());
        next.SetRotationAngle(before.GetRotationAngle());
    }
    auto& controller=*static_cast<JPH::WheeledVehicleController*>(constraint_->GetController());
    const auto& prior=*static_cast<const JPH::WheeledVehicleController*>(old.constraint_->GetController());
    controller.GetEngine().SetCurrentRPM(prior.GetEngine().GetCurrentRPM());
    controller.GetTransmission()=prior.GetTransmission();
    if (old.liftAngle_!=liftAngle_) positionBucket(old.liftAngle_);
    launchLeft_=old.launchLeft_;
    setBurnout(old.burnout_);
    suspension_=old.suspension_;
    steer_=old.steer_;
    load_=old.load_;
    braking_=old.braking_;
    tyreHeat_=old.tyreHeat_;
    serviceBrake_=old.serviceBrake_;
    paved_=old.paved_;
    landed_=old.landed_;
    impactJ_=old.impactJ_;
    trips_=old.trips_;
    tripped_=old.tripped_;
    if (!old.bikeDown()) rider_=old.rider_;
    roadKeys_=old.roadKeys_;
    skidKeys_=old.skidKeys_;
    held_=old.held_;
    heldSide_=old.heldSide_;
    driveGrip_=old.driveGrip_;
    steeringAuthority_=old.steeringAuthority_;
    steeringGrip_=old.steeringGrip_;
    if (trailer_ && old.trailer_) trailer_->resume(*old.trailer_);
}

void Vehicle::alignTrailer(glm::dvec3 at,float yaw,float pitch) {
    const auto axis=forward(yaw)*std::cos(double(pitch))-glm::dvec3(0,std::sin(pitch),0);
    const auto rear=at-axis*(fifthWheel+kingpin);
    world_.relocate(trailer_->body_,rear,yaw,{},pitch);
    for (JPH::uint i=0;i<4;++i) trailer_->constraint_->GetWheel(i)->SetAngularVelocity(0.f);
    trailer_->prev_=trailer_->cur_=trailer_->read();
    trailer_->traces_={};
    trailer_->tyreHeat_={};
}
}
