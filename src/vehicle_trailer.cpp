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

void Vehicle::alignTrailer(glm::dvec3 at,double yaw) {
    const auto rear = at-forward(yaw)*(fifthWheel+kingpin);
    world_.relocate(trailer_->body_,rear,float(yaw));
    for (JPH::uint i=0;i<4;++i) trailer_->constraint_->GetWheel(i)->SetAngularVelocity(0.f);
    trailer_->prev_=trailer_->cur_=trailer_->read();
}
}
