#include "vehicle.hpp"
#include "bike_clutch.hpp"
#include "bike_corner.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace phys {

namespace {


constexpr float kDryGrip = 2.45f;
constexpr float kLooseGrip = 1.8f;
constexpr float kFlatGrip = 0.5f;
constexpr std::pair<float, float> kSlipCurve[] = {
    {0.0f, 0.0f}, {5.0f, 1.0f}, {12.0f, 0.8f}, {30.0f, 0.55f}, {90.0f, 0.5f}
};

constexpr float kLooseScale=.66f,kLoosePeak=1.8f;
constexpr float bikeDrivePeak(gen::Model model) {
    return model==gen::Model::SuperBike ? 4.7f : 2.42f;
}

}

void Vehicle::configureTireFriction() {
    constraint_->SetCombineFriction([this](JPH::uint wheel, float& longitudinal, float& lateral,
                                          const JPH::Body& ground, const JPH::SubShapeID&) {
        float ice=1.f;
        if (world_.ice.winter && paved_) {
            const auto* tyre=constraint_->GetWheel(wheel);
            if (tyre->HasContact()) {
                const auto p=fromJoltPos(tyre->GetContactPosition());
                ice=world_.ice.grip({p.x,p.z});
            }
        }
        if (burnout_ && wheel>=2) {
            // The sliding rear contact transmits only a fraction of the motor torque.
            longitudinal=.15f*ice;
            lateral=.035f*ice;
            return;
        }
        if (launchLeft_>0.f && !flat_[wheel]) {
            // Hold peak drive traction irrespective of the sign or size of
            // wheel slip. Keep the lateral slip curve so the car can drift.
            const bool bike=gen::isBike(spec_.model);
            const float mu=ground.GetFriction();
            const float peak=bike ? bikeDrivePeak(spec_.model) : gen::isFormula(spec_.model) ? 4.7f : kDryGrip;
            const float scale=ice*(paved_ ? 1.f : kLooseScale)*(bike ? kBikeGrip : 1.f);
            longitudinal=scale*std::sqrt(peak*mu);
            lateral=scale*std::sqrt(lateral*mu*(bike ? grip_[wheel] : 1.f));
            return;
        }
        if (gen::isBike(spec_.model) && !flat_[wheel]) {
            const float surface=ground.GetFriction();
            longitudinal=kBikeGrip*std::sqrt(longitudinal*surface)*(paved_ ? 1.f : kLooseScale);
            if (wheel>=2) longitudinal*=driveGrip_;
            if (wheel>=2 || serviceBrake_) longitudinal=std::min(longitudinal,rider_.driveLimit);
            lateral=kBikeGrip*std::sqrt(lateral*surface*grip_[wheel])*(paved_ ? 1.f : .633f);
            longitudinal*=ice;
            lateral*=ice;
            return;
        }
        const float budget = flat_[wheel] ? kFlatGrip : !paved_ ? kLooseGrip :
            gen::isFormula(spec_.model) ? 4.65f : kDryGrip;


        const float scale = ice*std::sqrt(ground.GetFriction() / std::max(1.0f, (longitudinal + lateral) / budget));
        longitudinal = std::sqrt(longitudinal) * scale * driveGrip_;
        lateral = std::sqrt(lateral) * scale;
    });
}

void Vehicle::setLongitudinalGrip(int wheel) {
    if (flat_[wheel]) return;
    auto& curve = wheelSettings_[wheel]->mLongitudinalFriction;
    curve.Clear();
    // A rolling contact must transmit torque even at zero slip. Dropping
    // to zero each time the wheel catches up causes wheelspin every other
    // tick and prevents the automatic transmission from shifting up.
    // Slicks need useful grip even at tiny slip ratios, or the lightly
    // loaded rear axle flares to the limiter between contact impulses.
    if (gen::isFormula(spec_.model)) {
        curve.AddPoint(0.f,3.8f);
        curve.AddPoint(.08f,4.7f);
        curve.AddPoint(.25f,3.9f);
        curve.AddPoint(1.f,2.85f);
        return;
    }
    const bool roadBike=gen::isBike(spec_.model) && paved_ && !serviceBrake_ && wheel>=2;
    const bool sport=spec_.model==gen::Model::SuperBike;
    if (gen::isBike(spec_.model) && paved_ && serviceBrake_) {
        // Keep the front contact effective at high brake pressure. Bias
        // towards the loaded tyre and keep a peak near 8% longitudinal slip.
        const float grip=(sport ? 3.17f : 2.62f)*(wheel<2 ? 1.f : .84f);
        curve.AddPoint(0.f,grip);
        curve.AddPoint(.08f,1.12f*grip);
        curve.AddPoint(1.f,.97f*grip);
        return;
    }
    curve.AddPoint(0.f, roadBike ? bikeDrivePeak(spec_.model) : gen::isBike(spec_.model) ? 1.65f : 0.f);
    curve.AddPoint(0.08f, serviceBrake_ ? kDryGrip : roadBike ? 2.1f : kLoosePeak);
    curve.AddPoint(0.25f, serviceBrake_ ? 2.05f : 1.4f);
    curve.AddPoint(1.0f, serviceBrake_ ? 1.8f : 1.0f);
}

void Vehicle::setGrip(int wheel, float scale, bool surfaceChanged) {
    if (flat_[wheel] || (!surfaceChanged && std::abs(grip_[wheel] - scale) < 0.01f)) return;
    grip_[wheel] = scale;
    const float loosePeak = wheel < 2 ? 1.63f : 1.65f;
    const float pavedPeak = wheel < 2 ? 2.42f : kDryGrip;
    auto& curve = wheelSettings_[wheel]->mLateralFriction;
    curve.Clear();
    if (gen::isBike(spec_.model)) {
        constexpr float peak = 1.54f;
        curve.AddPoint(0.f,peak);
        curve.AddPoint(3.f,peak);
        curve.AddPoint(10.f,.58f*peak);
        curve.AddPoint(35.f,.35f*peak);
        return;
    }
    for (const auto [deg, grip] : kSlipCurve) {

        const float dryBite = paved_ ? 1.0f - glm::smoothstep(5.0f, 30.0f, deg) : 0.0f;
        curve.AddPoint(deg, std::lerp(loosePeak, pavedPeak, dryBite) * scale * grip);
    }
}

// Limit the ground run after a fall. Scale horizontal speed by the square
// root of distance remaining (v² = 2 a s), without adding energy when the
// surface has already slowed the bike. Keep vertical and angular motion free.
void Vehicle::slowFallenBike() {
    auto& bodies = world_.bodies();
    const auto* body = world_.system().GetBodyLockInterfaceNoLock().TryGetBody(body_);
    if (!body || rider_.skidLeft<0.f) return;
    if (!body->IsActive()) {
        rider_.skidLeft=-1.f; // Further impacts can move a resting wreck.
        return;
    }
    const auto centre = body->GetCenterOfMassPosition();
    const float bottom = body->GetWorldSpaceBounds().mMin.GetY();
    const float floor = world_.groundBelow(centre.GetX(),centre.GetZ(),float(centre.GetY())+.15f,bottom-.25f);
    if (bottom-floor>.15f) return;
    const auto delta = cur_.pos-prev_.pos;
    const float travel = float(glm::length(glm::dvec2(delta.x,delta.z)));
    rider_.skidLeft = std::max(0.f,rider_.skidLeft-travel);
    const float limit = rider_.skidSpeed*std::sqrt(rider_.skidLeft/Riding::skidRange);
    const auto v = body->GetLinearVelocity();
    const float speed = glm::length(glm::vec2(v.GetX(),v.GetZ()));
    if (speed<=limit) return;
    const float scale = limit/speed;
    bodies.SetLinearVelocity(body_,JPH::Vec3(v.GetX()*scale,v.GetY(),v.GetZ()*scale));
}

void Vehicle::bikeFall() {
    const auto up=cur_.rot*glm::vec3(0,1,0);
    if (bikeDown()) {
        slowFallenBike();
        rider_.fallTime+=World::kStep;
        rider_.lean*=std::exp(-World::kStep*6.f);
        if (rider_.fallTime>=.15f && up.y<.5f) rider_.released=true;
        return;
    }
    if (rider_.launchLean!=0.f && !wheelsOnGround() && up.y>.65f) {
        const float rate=.40f*rider_.launchLean*glm::smoothstep(5.f,14.f,forwardSpeed());
        const auto axis=cur_.rot*glm::vec3(1,0,0);
        world_.bodies().AddLinearAndAngularVelocity(body_,JPH::Vec3::sZero(),toJolt(axis*rate));
        rider_.launchLean=0.f;
    }
    const auto v=velocity(),forward=cur_.rot*glm::vec3(0,0,1);
    const glm::vec2 travel(v.x,v.z),axis(forward.x,forward.z);
    const float sideways=travel.x*axis.y-travel.y*axis.x;
    const bool sidewaysSkid=glm::length(travel)>8.f && wheelsOnGround() &&
        std::abs(sideways)>=std::abs(glm::dot(travel,axis)) && glm::length(axis)>.5f;
    rider_.unbalanced=sidewaysSkid ? rider_.unbalanced+World::kStep : 0.f;
    const bool wheelie = rider_.liftTime>0 && !rider_.stoppie && forward.y>.5f;
    const float limit = wheelie ? .27f : .48f;
    if (rider_.unbalanced<.05f && up.y>limit) return;

    auto& bi=world_.bodies();
    rider_.skidSpeed=glm::length(travel);
    launchLeft_=0.f;
    setBurnout(false);
    rider_.ridingShape=bi.GetShape(body_);
    world_.system().RemoveStepListener(constraint_);
    world_.system().RemoveConstraint(constraint_);
    bi.SetShape(body_,carCollisionShape(spec_,0.f),false,JPH::EActivation::Activate);
    load_=0.f;
    if (sidewaysSkid) {
        const auto omega=toGlm(bi.GetAngularVelocity(body_));
        const float side=std::copysign(1.f,sideways);
        const float roll=std::min(5.8f,std::abs(sideways)*.47f);
        const float add=std::max(0.f,roll+side*glm::dot(omega,forward));
        bi.AddLinearAndAngularVelocity(body_,JPH::Vec3::sZero(),toJolt(-forward*side*add));
    }
}

std::optional<glm::dvec3> Vehicle::remountPosition() const {
    if (glm::length(velocity())>2.f) return {};
    auto p=precisePosition();
    const float ground=world_.groundBelow(p.x,p.z,float(p.y+1.),float(p.y-2.));
    if (ground<=p.y-1.99) return {};
    p.y=ground+.10;
    return p;
}

bool Vehicle::remount() {
    if (!bikeDown()) return true;
    const auto p=remountPosition();
    if (!p) return false;
    teleport(*p);
    return true;
}

void Vehicle::backBike(JPH::WheeledVehicleController& controller,float speed,float effort) {
    // Walk the bike back in neutral. Ease off the push at walking pace,
    // leaving gravity and the tyres in control on a slope.
    rider_.pushing=true;
    controller.GetTransmission().Set(0,0.f);
    const float push=1.35f*effort*(1.f-glm::smoothstep(.85f,1.55f,-speed));
    if (push>0.f) world_.bodies().AddForce(body_,toJolt(cur_.rot*glm::vec3(0,0,-spec_.mass*push)));
}

float Vehicle::forwardSpeed() const {
    auto front = cur_.rot * glm::vec3(0,0,1);
    if (rider_.liftTime>0 && !rider_.stoppie && !bikeDown()) {
        const auto* rear = constraint_->GetWheel(2);
        if (!rear->HasContact()) rear=constraint_->GetWheel(3);
        if (rear->HasContact()) {
            const auto normal = toGlm(rear->GetContactNormal());
            const auto tangent = front-normal*glm::dot(front,normal);
            if (glm::dot(tangent,tangent)>.01f) front=glm::normalize(tangent);
        }
    }
    return glm::dot(velocity(),front);
}

int Vehicle::wheelsOnGround() const {
    if (bikeDown()) return 0;
    int n = 0;
    for (JPH::uint i = 0; i < 4; ++i) n += constraint_->GetWheel(i)->HasContact() ? 1 : 0;
    return n;
}

float Vehicle::rearWheelspin() const {
    float tread = 0.f;
    for (int i : {2, 3}) {
        const auto* wheel = constraint_->GetWheel(i);
        if (wheel->HasContact()) tread = std::max(tread, std::abs(wheel->GetAngularVelocity()) * spec_.wheelR);
    }
    return std::max(0.f, tread - std::abs(forwardSpeed()));
}

float Vehicle::bikeGrip(const DriveInput& in, float speed, float dt, float throttle) {
    const float v=glm::length(velocity());
    const auto rear=rollingAngle(speed,2);
    const float slip=std::abs(rear.value_or(0.f));
    const bool rolling=in.asphalt && !in.handbrake;
    if (rear && v>5.f && slip>(rolling ? .08f : .055f) && v*std::sin(slip)>1.f)
        rider_.slide=std::min(1.f,rider_.slide+dt*3.5f);
    else if (rear && in.asphalt && !in.handbrake && !serviceBrake_ && slip<.045f)
        rider_.slide=std::max(0.f,rider_.slide-20.f*dt);
    else if (v<4.f || (rear && slip<.028f && !in.handbrake && std::abs(in.throttle)<.45f))
        rider_.slide=std::max(0.f,rider_.slide-dt*(v<4.f ? 4.f : .8f));

    if (rider_.slide>0.f && rear && wheelsOnGround()>=2 && speed>5.f) {
        const float yaw = world_.bodies().GetAngularVelocity(body_).GetY();
        const float turn = -speed*std::tan(steer_*kMaxSteer)/spec_.wheelbase;
        const float error = yaw-turn;
        if (error*(*rear)>0.f) {
            const float resistance = (in.handbrake ? 18.f : 4.f)*(1.f-glm::smoothstep(.14f,.38f,slip));
            const float damping = std::clamp(error*resistance,-9.f,9.f);
            const float inertia = spec_.mass*(spec_.length*spec_.length+4.f*spec_.half.x*spec_.half.x)/12.f;
            world_.bodies().AddTorque(body_,JPH::Vec3(0,-inertia*damping,0));
        }
    }

    // The driven tyre can transmit more force along the road than across it.
    // Using the lateral peak for both axes exhausted rear grip on small
    // steering corrections under power. Match the contact solver's drive
    // peak here and keep the throttle controller in its original units.
    const float lateral=in.asphalt ? kBikeAsphalt : kBikeLoose;
    const float turn = speed * speed * std::abs(std::tan(steer_ * kMaxSteer)) / (9.81f * spec_.wheelbase);
    const auto force=poweredCorner(in,spec_,speed,turn,lateral);
    const float corner=throttle>0.f && !in.handbrake && !serviceBrake_ ? force.taper :
                       glm::smoothstep(.2f,.95f,turn);
    const bool powering=!in.asphalt && throttle>0.f && !in.handbrake && !serviceBrake_ && !flat_[0] && !flat_[2];
    driveGrip_=powering ? std::lerp(kLooseDriveGain,1.f,corner) : 1.f;
    const float loosePeak=kLooseScale*kBikeGrip*std::sqrt(kLoosePeak*World::kGroundFriction);
    const float rearPeak=rolling && !serviceBrake_ && !flat_[2]
        ? kBikeGrip*std::sqrt(bikeDrivePeak(spec_.model)*World::kGroundFriction)
        : (powering ? std::lerp(loosePeak,lateral,corner) : lateral)*driveGrip_;
    float rearEffort = 0.f;
    for (int axle : {0,2}) {
        float drive=0,load=0;
        for (int i=axle;i<axle+2;++i) {
            const auto* wheel=constraint_->GetWheel(i);
            if (!wheel->HasContact()) continue;
            drive+=std::abs(wheel->GetLongitudinalLambda());
            load+=std::max(0.f,wheel->GetSuspensionLambda());
        }
        if (axle==2) rearEffort=drive/std::max(.01f,load*lateral);
        const float used=drive/std::max(.01f,load*(axle==2 ? rearPeak : lateral));
        float grip=std::max(.06f,1.f-used*used);
        if (axle==2) {
            const float skid=in.asphalt && !serviceBrake_ ? glm::smoothstep(.032f,.13f,slip) : 1.f;
            grip*=in.handbrake ? .02f : 1.f-.76f*rider_.slide*skid;
        } else if (rider_.slide>0.f) {
            const float front=rollingAngle(speed,0).value_or(0.f);
            const float error=std::abs(front-steer_*kMaxSteer);
            const float skid=front*steer_>0.f ? glm::smoothstep(.05f,.14f,error) : 1.f;
            grip*=1.f-.64f*rider_.slide*rider_.slide*skid;
        }
        grip_[axle]=grip_[axle+1]=grip;
    }

    // Reserve lateral force before the next contact solve. Feedback from
    // the previous step alone cannot catch a gear change or engine braking
    // after a hard stop. Deliberate braking can still overwhelm the tyres.
    rider_.driveLimit=2.f*kBikeGrip;
    if (in.handbrake || serviceBrake_ || flat_[2]) return throttle;
    const float fast=in.asphalt ? glm::smoothstep(25.f,36.f,speed) : 0.f;
    if (powering && turn>.1f && rider_.slide==0.f) {
        const float spare=std::max(kBikeDriveReserve,force.drive-.025f);
        const float demand=force.request;
        rider_.driveLimit=rearPeak*std::lerp(spare,1.f,std::max(demand,corner));
    }
    if (in.asphalt && turn>.2f) {
        const float launch=kBikeAsphalt*std::sqrt(std::max(throttle>0.f ? .29f : .14f,1.f-turn*turn*.88f));
        const float limit=std::lerp(launch,rearPeak,fast);
        rider_.driveLimit=throttle>0.f ? std::lerp(rearPeak,limit,corner) : limit;
    }
    const float rearLoad=.5f*spec_.mass*9.81f;
    const float drag=resistanceForce(spec_,speed,true);
    if (in.keys && !rider_.liftTime && !rider_.slide) {
        // Budget acceleration after overcoming rolling and air resistance.
        // On release the clutch can also brake the rear wheel. Leave room
        // for the tighter coasting line while it catches up to road speed.
        const float cruise=throttle>0.f ? std::min(drag/rearLoad,rearPeak) : 0.f;
        const float spare=std::lerp(cruise,rearPeak,force.drive);
        rider_.driveLimit=std::lerp(rider_.driveLimit,spare,glm::smoothstep(4.f,9.f,speed));
    }
    if (throttle<=0.f) return throttle;
    const float straight = spec_.model==gen::Model::SuperBike ? 1.68f : 1.16f;
    const float banked=std::lerp(.34f,.2f,fast);
    float budget=in.asphalt ? std::lerp(straight,banked,corner)
                            : std::lerp(.8f*driveGrip_,.38f,corner);
    budget=std::min(budget,rider_.driveLimit/lateral);
    const float running=in.asphalt ? glm::smoothstep(8.f,18.f,speed) : 0.f;
    if (running>0.f && corner>0.f) {
        const auto& engine=static_cast<const JPH::WheeledVehicleController*>(constraint_->GetController())->GetEngine();
        const float omega=rpm()*(glm::two_pi<float>()/60.f);
        const float watts=std::max(1.f,spec_.torqueNm*engine.mNormalizedTorque.GetValue(rpm()/spec_.maxRpm)*omega);
        const float losses=drag*speed+engine.mInertia*engine.mAngularDamping*omega*omega;
        const float demand=losses+kBikeDriveReserve*std::max(0.f,watts-losses);
        const float relief=running*corner;
        const float traction=rearLoad*rider_.driveLimit*.95f;
        const float drive=std::min(demand/speed,traction);
        const float settle=glm::smoothstep(.15f,.9f,std::abs(rider_.rate))*glm::smoothstep(.68f,.84f,losses/watts);
        throttle=std::min(throttle,std::lerp(1.f,std::min(1.f,drive*speed/watts)*(1.f-.42f*settle),relief));
        // Keep the effort feedback from cutting power below the new target.
        budget=std::max(budget,running*drive/(rearLoad*kBikeAsphalt));
    }
    const float spin = rearWheelspin();
    if (sportLaunch(spec_) && in.asphalt && throttle>.75f &&
        speed>=-.1f && speed<8.f && turn<.2f && spin<.1f && !rider_.slide) return throttle;
    const float rate = 3.5f * (budget - rearEffort) - 4.f * glm::smoothstep(.10f, .75f, spin);
    return std::clamp(load_ + dt * std::clamp(rate, -8.f, 4.f), 0.f, throttle);
}

void Vehicle::puncture(int wheel) {
    if (wheel < 0 || wheel > 3 || flat_[std::size_t(wheel)]) return;
    flat_[std::size_t(wheel)] = true;
    if (gen::isBike(spec_.model)) puncture(wheel ^ 1); // Both contacts support the same tyre.

    JPH::WheelSettingsWV& s = *wheelSettings_[std::size_t(wheel)];
    s.mRadius = spec_.wheelR * kFlatRadius;
    // Opposite flats otherwise rock between two diagonal contact pairs.
    // Share that diagonal height difference across both suspension mounts.
    const float sag = (spec_.wheelR - s.mRadius) * (wheel==0 || wheel==3 ? 1.f : -1.f);
    for (int i=0; i<4; ++i) {
        auto& mount = wheelSettings_[i]->mPosition;
        const float side = i==0 || i==3 ? -1.f : 1.f;
        mount.SetY(mount.GetY() + side * sag * .25f);
    }
    s.mLongitudinalFriction.Clear();
    s.mLongitudinalFriction.AddPoint(0.0f, 0.0f);
    s.mLongitudinalFriction.AddPoint(0.1f, kFlatGrip);
    s.mLateralFriction.Clear();
    s.mLateralFriction.AddPoint(0.0f, 0.0f);
    s.mLateralFriction.AddPoint(5.0f, kFlatGrip);
    world_.bodies().ActivateBody(body_);
}

}
