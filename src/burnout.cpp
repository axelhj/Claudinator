#include "vehicle.hpp"
#include "road_drivetrain.hpp"

namespace phys {

void Vehicle::setBurnout(bool active) {
    if (active==burnout_) return;
    burnout_=active;
    auto& c=*static_cast<JPH::WheeledVehicleController*>(constraint_->GetController());
    auto& box=c.GetTransmission();
    box.mMode=active ? JPH::ETransmissionMode::Manual : JPH::ETransmissionMode::Auto;
    box.Set(active ? 1 : 0,active ? 1.f : 0.f);
    driveAxles(c.GetDifferentials(),spec_,active);
}

bool Vehicle::driveBurnout(const DriveInput& in,float dt) {
    const auto contact=[&](int i) { return constraint_->GetWheel(i)->HasContact(); };
    const bool ready=in.burnout && !in.handbrake && !in.brake && !rider_.liftTime &&
        !flat_[2] && !flat_[3] && spec_.model!=gen::Model::FreightTrailer &&
        glm::length(velocity())<(burnout_ ? 3.5f : 1.65f) &&
        (contact(0) || contact(1)) && (contact(2) || contact(3));
    setBurnout(ready);
    if (!ready) return false;

    const float speed=forwardSpeed();
    auto& c=*static_cast<JPH::WheeledVehicleController*>(constraint_->GetController());
    if (!serviceBrake_) {
        serviceBrake_=true;
        for (int i=0;i<4;++i) setLongitudinalGrip(i);
    }
    driveGrip_=1.f;
    braking_=0.f;
    if (gen::isBike(spec_.model)) {
        rider_.slide=0.f;
        rider_.driveLimit=2.f;
        steerBike(in,speed,dt);
        moveRider(in,dt);
        c.GetEngine().mAngularDamping=kBikeDamping;
    } else steerCar(in,speed,dt);
    c.GetTransmission().mClutchStrength=kClutch;
    for (int i=0;i<4;++i) setGrip(i,i<2 ? 1.f : .035f);

    // Cut power at redline, then let the engine pick up again below it.
    const float revs=rpm()/spec_.maxRpm;
    load_=revs>=(load_>0.f ? .99f : .93f) ? 0.f : 1.f;
    const float weight=spec_.mass*9.81f;
    const float brake=std::clamp((.015f+.052f*speed)*weight*spec_.wheelR/
                                 (2.f*wheelSettings_[0]->mMaxBrakeTorque),0.f,.45f);
    c.SetDriverInput(load_,steer_,brake,0.f);
    auto& bodies=world_.bodies();
    bodies.ActivateBody(body_);
    // Bias the small remaining contact force into a turn about the loaded front axle.
    const auto up=cur_.rot*glm::vec3(0,1,0);
    const float yaw=glm::dot(toGlm(bodies.GetAngularVelocity(body_)),up);
    const float fraction=std::clamp(steer_+yaw,-1.f,1.f);
    const float push=.14f*weight*fraction;
    bodies.AddForce(body_,toJolt(cur_.rot*glm::vec3(push,0,0)));
    bodies.AddTorque(body_,toJolt(up*(-.5f*spec_.wheelbase*push)));
    return true;
}

}
