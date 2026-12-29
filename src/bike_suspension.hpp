#pragma once

#include "vehicle.hpp"

#include <Jolt/Physics/Vehicle/VehicleCollisionTester.h>

namespace phys {

// A cylinder rolling over the lip of a step touches the corner before
// the tread reaches the upper surface. Taking that radial contact normal
// as the road grade converts forward speed into a violent fork impulse.
// Keep the cylinder's compression and support point, but sample the road
// beneath the axle for the direction of support on small static edges.
class BikeContact final : public JPH::VehicleCollisionTester {
    JPH::VehicleCollisionTesterCastCylinder tyre_{layers::kWheel};
    JPH::VehicleCollisionTesterRay road_{layers::kWheel};
    const JPH::Body& bike_;
public:
    explicit BikeContact(const JPH::Body& bike) : VehicleCollisionTester(layers::kWheel),bike_(bike) {}

    bool Collide(JPH::PhysicsSystem& system,const JPH::VehicleConstraint& vehicle,JPH::uint wheel,
            JPH::RVec3Arg origin,JPH::Vec3Arg direction,const JPH::BodyID& id,JPH::Body*& ground,
            JPH::SubShapeID& shape,JPH::RVec3& position,JPH::Vec3& normal,float& length) const override {
        if (!tyre_.Collide(system,vehicle,wheel,origin,direction,id,ground,shape,position,normal,length))
            return false;
        if (normal.GetY()>.999f || !ground->IsStatic() || bike_.GetLinearVelocity().LengthSq()<81.f)
            return true;
        JPH::Body* base;
        JPH::SubShapeID part;
        JPH::RVec3 point;
        JPH::Vec3 up;
        const auto sample=[&](JPH::RVec3Arg from,JPH::Vec3& surface) {
            float reach;
            return road_.Collide(system,vehicle,wheel,from,direction,id,base,part,point,surface,reach)
                && base->IsStatic() && surface.GetY()>.94f && std::abs(reach-length)<.175f;
        };
        // A missing surface, a tall step, or a genuine incline retains
        // the complete tyre response. No extra ground contact is created.
        if (!sample(origin,up)) return true;
        if (normal.Dot(up)<.999f) normal=up;
        if (up.GetY()>.999f) return true;
        // A bevel can be long enough to contain the axle. Only smooth
        // that local slope if the road either side is nearly parallel.
        const auto velocity=bike_.GetLinearVelocity();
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
    // A sharp compression also needs the short-lived yaw correction.
    if (remaining<=0.f) return;
    const float target=-speed*std::tan(bike.steering()*Vehicle::kMaxSteer)/spec.wheelbase;
    const float yaw=std::clamp(80.f*slip-10.f*(spin.y-target),-4.1f,4.1f);
    const float roll=std::clamp(-14.f*right.y-3.f*glm::dot(spin,forward),-2.5f,2.5f);
    const float ease=glm::smoothstep(0.f,.16f,remaining);
    world.bodies().AddTorque(bike.id(),toJolt((forward*roll+glm::vec3(0,yaw,0))*(spec.mass*ease)));
}

}
