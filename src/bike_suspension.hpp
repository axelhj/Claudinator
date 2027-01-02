#pragma once

#include "vehicle.hpp"

#include <Jolt/Physics/Vehicle/VehicleCollisionTester.h>

namespace phys {

// A cylinder rolling over the lip of a step touches the corner before
// the tread reaches the upper surface. Taking that radial contact normal
// as the road grade converts forward speed into a violent fork impulse.
// Keep the cylinder's compression and support point, but sample the road
// beneath the axle for the direction of support on small static edges.
class WheelContact final : public JPH::VehicleCollisionTester {
    JPH::VehicleCollisionTesterCastCylinder tyre_{layers::kWheel};
    JPH::VehicleCollisionTesterRay road_{layers::kWheel};
    const JPH::Body& body_;
    bool bike_;
public:
    WheelContact(const JPH::Body& body,bool bike) : VehicleCollisionTester(layers::kWheel),body_(body),bike_(bike) {}

    bool Collide(JPH::PhysicsSystem& system,const JPH::VehicleConstraint& vehicle,JPH::uint wheel,
            JPH::RVec3Arg origin,JPH::Vec3Arg direction,const JPH::BodyID& id,JPH::Body*& ground,
            JPH::SubShapeID& shape,JPH::RVec3& position,JPH::Vec3& normal,float& length) const override {
        if (!tyre_.Collide(system,vehicle,wheel,origin,direction,id,ground,shape,position,normal,length))
            return false;
        const bool vertical=std::abs(normal.GetY())<=.01f;
        // An edge shared by two coplanar triangles can report a cylinder
        // overlap at zero travel. Confirm the same plane under the axle
        // before replacing it. A real step has a different support height.
        const bool overlap=bike_ && length<=.001f && normal.GetY()>.94f;
        if ((!bike_ && !vertical) || (!overlap && normal.GetY()>.999f) || !ground->IsStatic() ||
            (!overlap && body_.GetLinearVelocity().LengthSq()<81.f)) return true;
        // A broadside slide into a kerb still needs the actual kerb
        // contact to trip the suspension.
        if (vertical && std::abs(body_.GetRotation().RotateAxisZ().Dot(body_.GetLinearVelocity()))<9.f)
            return true;
        JPH::Body* base;
        JPH::SubShapeID part;
        JPH::RVec3 point;
        JPH::Vec3 up;
        float reach;
        if (overlap) {
            if (road_.Collide(system,vehicle,wheel,origin,direction,id,base,part,point,up,reach)
                && base->IsStatic() && reach>.08f && normal.Dot(up)>.999f
                && std::abs(JPH::Vec3(position-point).Dot(up))<.02f) {
                ground=base;
                shape=part;
                position=point;
                length=reach;
                normal=up;
            }
            return true;
        }
        const auto sample=[&](JPH::RVec3Arg from,JPH::Vec3& surface) {
            return road_.Collide(system,vehicle,wheel,from,direction,id,base,part,point,surface,reach)
                && base->IsStatic() && surface.GetY()>.94f && (vertical || std::abs(reach-length)<.175f);
        };
        if (!sample(origin,up)) return true;
        // A seam or parapet can touch the tyre's sidewall first. Its
        // horizontal normal cannot support a suspension spring. Keep
        // chassis impacts, but support the wheel on the tread below.
        if (vertical) {
            ground=base;
            shape=part;
            position=point;
            length=reach;
            normal=up;
            return true;
        }
        if (normal.Dot(up)<.999f) normal=up;
        if (up.GetY()>.999f) return true;
        const auto velocity=body_.GetLinearVelocity();
        const auto offset=JPH::Vec3(velocity.GetX(),0,velocity.GetZ()).NormalizedOr(JPH::Vec3::sZero())*1.25f;
        JPH::Vec3 before,after;
        if (sample(origin-offset,before) && sample(origin+offset,after) && before.Dot(after)>.9998f &&
            before.Dot(up)<.999f) normal=(before+after).Normalized();
        return true;
    }

    void PredictContactProperties(JPH::PhysicsSystem& system,const JPH::VehicleConstraint& vehicle,JPH::uint wheel,
            JPH::RVec3Arg origin,JPH::Vec3Arg direction,const JPH::BodyID& id,JPH::Body*& ground,
            JPH::SubShapeID& shape,JPH::RVec3& position,JPH::Vec3& normal,float& length) const override {
        tyre_.PredictContactProperties(system,vehicle,wheel,origin,direction,id,ground,shape,position,normal,length);
    }
};

// Steering lean is modelled separately from the two virtual supports
// under each tyre. A gentle crest can unload one side of the chassis
// without a sharp bump. At speed, damp that rocking relative to the
// pavement so successive steering reversals don't amplify it.
inline void settleBike(World& world,const Vehicle& bike,float speed,float remaining,
                       const JPH::VehicleConstraint& suspension,float fast) {
    const auto frame=bike.body(1.f);
    const auto right=glm::vec3(frame[0]),forward=glm::vec3(frame[2]);
    const auto spin=toGlm(world.bodies().GetAngularVelocity(bike.id()));
    const float slip=std::atan2(glm::dot(bike.velocity(),right),speed);
    if (std::abs(right.y)>.22f || std::abs(forward.y)>.22f || std::abs(slip)>.069f) return;
    const auto& spec=bike.spec();
    if (fast>0.f) {
        glm::vec3 normal(0.f);
        for (int i=0;i<4;++i) {
            const auto* w=suspension.GetWheel(i);
            if (w->HasContact()) normal+=toGlm(w->GetContactNormal());
        }
        if (normal.y>.9f) {
            const float tilt=glm::dot(right,glm::normalize(normal));
            const float correction=std::clamp(-25.f*tilt-3.5f*glm::dot(spin,forward),-3.f,3.f);
            world.bodies().AddTorque(bike.id(),toJolt(forward*(correction*spec.mass*fast)));
        }
    }
    if (remaining<=0.f) return;
    const float target=-speed*std::tan(bike.steering()*Vehicle::kMaxSteer)/spec.wheelbase;
    const float yaw=std::clamp(80.f*slip-10.f*(spin.y-target),-4.1f,4.1f);
    const float roll=std::clamp(-14.f*right.y-3.f*glm::dot(spin,forward),-2.5f,2.5f);
    const float ease=glm::smoothstep(0.f,.16f,remaining);
    world.bodies().AddTorque(bike.id(),toJolt((forward*roll+glm::vec3(0,yaw,0))*(spec.mass*ease)));
}

// A tyre leaving the pavement can lose both virtual supports before
// the other axle has come down. Check for a small step below a newly
// unloaded support, relative to the chassis plane, only on that edge.
inline bool descendingKerb(World& world,const Vehicle& bike,const JPH::VehicleConstraint& suspension,
                           const std::array<float,4>& prior,float extended) {
    for (int i=0;i<4;++i) {
        if (prior[i]>=extended || suspension.GetWheel(i)->HasContact()) continue;
        const auto frame=bike.body(1.f);
        const auto& spec=bike.spec();
        const auto offset=glm::vec3(frame[0])*(i%2 ? -spec.track : spec.track)+
                          glm::vec3(frame[2])*(i<2 ? .5f : -.5f)*spec.wheelbase;
        const auto p=bike.precisePosition()+glm::dvec3(offset);
        const float h=float(p.y);
        const float drop=h-world.groundBelow(p.x,p.z,h+.05f,h-.28f);
        if (drop>.075f && drop<.23f) return true;
    }
    return false;
}

// The front can regain lateral grip a few frames before the rear.
// Resist excess yaw during that handover, without steering the rider
// into the turn, changing tyre grip or suppressing a real fall.
inline void settleKerb(World& world,const Vehicle& bike,float speed,float remaining) {
    const auto frame=bike.body(1.f);
    const auto up=glm::vec3(frame[1]);
    if (up.y<.94f) return;
    const auto& spec=bike.spec();
    const float rate=glm::dot(toGlm(world.bodies().GetAngularVelocity(bike.id())),up);
    const float target=-speed*std::tan(bike.steering()*Vehicle::kMaxSteer)/spec.wheelbase;
    const float slip=std::atan2(glm::dot(bike.velocity(),glm::vec3(frame[0])),speed);
    if (std::abs(slip)>.32f) return;
    const float excess=rate-std::clamp(rate,-std::abs(target),std::abs(target));
    const float drift=slip-std::clamp(slip,-.045f,.045f);
    const float damp=std::clamp(28.f*excess-120.f*drift,-24.f,24.f);
    const float inertia=spec.mass*(spec.length*spec.length+4.f*spec.half.x*spec.half.x)/12.f;
    const auto forward=glm::vec3(frame[2]);
    const float spin=glm::dot(toGlm(world.bodies().GetAngularVelocity(bike.id())),forward);
    const float roll=std::clamp(-12.f*frame[0].y-2.5f*spin,-2.5f,2.5f);
    const auto torque=forward*(roll*spec.mass)-up*(damp*inertia);
    world.bodies().AddTorque(bike.id(),toJolt(torque*glm::smoothstep(0.f,.1f,remaining)));
}

}
