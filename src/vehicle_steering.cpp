#include "vehicle.hpp"
#include "saetta_grip.hpp"
#include "bike_corner.hpp"

namespace phys {

std::optional<float> Vehicle::rollingAngle(float speed,int axle) const {
    const auto& bodies = world_.bodies();
    const auto center = bodies.GetCenterOfMassPosition(body_);
    const glm::vec3 linear = velocity();
    const glm::vec3 angular = toGlm(bodies.GetAngularVelocity(body_));
    const glm::vec3 forward = cur_.rot * glm::vec3(0, 0, 1);
    const glm::vec3 up = cur_.rot * glm::vec3(0, 1, 0);
    float angle = 0.0f;
    int contacts = 0;


    for (int index = axle; index < axle+2; ++index) {
        const auto* wheel = constraint_->GetWheel(index);
        if (!wheel->HasContact()) continue;

        const auto normal = toGlm(wheel->GetContactNormal());
        const auto tangent = forward - glm::dot(forward, normal) * normal;
        if (glm::dot(normal, up) < .5f) continue;
        const auto ahead = glm::normalize(tangent);
        const auto left = glm::cross(ahead, normal);
        const auto offset = toGlm(wheel->GetContactPosition() - center);
        const auto contactVelocity = (linear + glm::cross(angular, offset)) * (speed < 0.0f ? -1.0f : 1.0f);
        const float longitudinal = glm::dot(contactVelocity, ahead);
        if (longitudinal < 1.0f) continue;

        angle += std::atan2(glm::dot(contactVelocity, left), longitudinal);
        ++contacts;
    }

    return contacts > 0 ? std::optional<float>(angle / float(contacts)) : std::nullopt;
}

float Vehicle::carKeyAuthority(const DriveInput& in,float speed,float dt) {
    const bool slow=std::abs(speed)<(in.asphalt ? 1.f : 10.f/3.6f);
    const auto angle=!slow && !steeringAuthority_.unlocked ? rollingAngle(speed,0) : std::nullopt;
    if (slow && wheelsOnGround()>0) steeringGrip_={};
    steeringGrip_=estimateSteeringGrip(steeringGrip_,angle,dt);
    const float precision=tapSteering(speed,spec_.wheelbase,kMaxSteer);
    const float ordinary=slow ? 1.f : steeringGripLimit(steeringGrip_,in.steer,kMaxSteer,precision);
    steeringAuthority_=steeringAuthority(steeringAuthority_,in.steer,ordinary,dt);
    if (fastCar(spec_) && in.asphalt && !in.handbrake && speed>12.f) {
        // Full rack lock scrubs across the bend. Retain the tap window,
        // then let a held key use the tyre's peak plus some oversteer.
        const float bite=gen::isFormula(spec_.model) ? 14.f+roadDownforce(spec_,speed)/spec_.mass : 12.f;
        const float turn=std::atan(spec_.wheelbase*bite/(speed*speed));
        const float rack=std::lerp(1.f,(turn+.086f)/kMaxSteer,glm::smoothstep(12.f,23.f,speed));
        return std::min(steeringAuthority_.limit,rack);
    }
    return steeringAuthority_.limit;
}

void Vehicle::steerCar(const DriveInput& controls, float speed, float dt) {
    auto in=controls;
    if (in.keys && roadCar(spec_.model)) {
        const float side=glm::dot(velocity(),cur_.rot*glm::vec3(1,0,0));
        const bool reversing=gear()<0 || (in.throttle<0.f && speed<.1f);
        in.steer=skidKeys_.update(in.steer,speed,side,reversing);
    } else skidKeys_={};
    float limit = 1.0f / (1.0f + std::abs(speed) * 0.025f);
    float want = std::clamp(in.steer, -1.0f, 1.0f);
    float response = std::min(dt * 9.2f, 1.0f);
    if (in.keys) {
        const float side = want > 0.0f ? 1.0f : want < 0.0f ? -1.0f : 0.0f;
        const bool sameSide = side == heldSide_;
        const float previousHold = sameSide ? held_ : 0.0f;
        const bool countersteering = !sameSide && side * steer_ < -0.10f;
        held_ = side == 0.0f ? 0.0f : countersteering ? kLightHold : previousHold + dt;
        heldSide_ = side;
        const bool held = held_ >= kLightHold;
        if (!in.asphalt && held && previousHold < kLightHold && !countersteering)
            response = glm::mix(response, 1.0f, keyPrecision(speed));
        want *= keyGain(speed, held);
    } else {
        held_ = heldSide_ = 0.0f;
    }
    if (!in.keys && in.asphalt) {
        limit = roadSteeringLimit(speed, spec_.wheelbase);
        if (fastCar(spec_) && !in.handbrake)
            limit *= 1.f + .62f*glm::smoothstep(12.f,23.f,speed);
        if (gen::isFormula(spec_.model) && !in.handbrake)
            limit *= 1.f+roadDownforce(spec_,speed)/(9.81f*spec_.mass);
        want = std::clamp(in.steer, -1.0f, 1.0f);
        response = 1 - std::exp(-(want == 0 ? 10.5f : 8.0f) * dt);
    }
    if (in.keys) {
        const float keyLock=carKeyAuthority(in,speed,dt);
        const float roadSteer = roadKeys_.update(in.steer, speed, spec_.wheelbase, kMaxSteer, dt, steer_, keyLock);
        if (in.asphalt || steeringAuthority_.unlocked) steer_ = roadSteer;
        else {
            const float change = (in.steer == 0.0f ? 20.0f : 10.0f) * dt;
            steer_ += std::clamp((std::clamp(want, -keyLock, keyLock) - steer_) * response, -change, change);
        }
    } else {
        steeringAuthority_ = {};
        steeringGrip_ = {};
        roadKeys_.reset();
        steer_ += (want * limit - steer_) * response;
    }
    if (!fastCar(spec_) || !in.asphalt || in.handbrake || speed<=9.f ||
        flat_[0] || flat_[1] || flat_[2] || flat_[3] || wheelsOnGround()<3) return;
    // A small yaw moment models differential braking. Allow normal tyre
    // slip, then oppose excess rotation as well as a tail already stepping
    // out. Bound the moment by axle load and track. Never set heading or
    // velocity directly, and leave the handbrake and low-speed power slide free.
    const auto up=cur_.rot*glm::vec3(0,1,0);
    const auto across=cur_.rot*glm::vec3(1,0,0);
    const float slip=std::atan2(glm::dot(velocity(),across),speed);
    const float rate=glm::dot(toGlm(world_.bodies().GetAngularVelocity(body_)),up);
    const float target=-speed*std::tan(steer_*kMaxSteer)/spec_.wheelbase;
    const float bite=gen::isFormula(spec_.model) ? 14.f+roadDownforce(spec_,speed)/spec_.mass : 14.f;
    const float turn=std::clamp(target,-bite/speed,bite/speed);
    const float drift=slip-std::clamp(slip,-.056f,.056f);
    const float gain=glm::smoothstep(9.f,21.f,speed)*glm::smoothstep(.048f,.13f,std::abs(slip));
    if (gain==0.f) return;
    const float moment=std::clamp(8.f*drift+1.05f*(turn-rate),-1.f,1.f);
    const float load=spec_.mass*9.81f+roadDownforce(spec_,speed);
    world_.bodies().AddTorque(body_,toJolt(up*(gain*moment*.52f*load*spec_.track)));
}

void Vehicle::steerBike(const DriveInput& in, float speed, float dt) {
    const float v = std::abs(speed);
    // Direct bars when manoeuvring, then steer by asking for lateral g.
    const float balance = glm::smoothstep(15.f/3.6f,30.f/3.6f,v);
    const float curvature = 9.81f * spec_.wheelbase / std::max(9.f,v*v);
    const float request = std::clamp(in.steer,-1.f,1.f);
    auto& keys = rider_.keys;
    float input = request;
    if (in.keys && std::abs(request)>=.99f) {
        // Allow a short neutral gap while moving between A and D. A reversal
        // changes the response time only. Both directions have the same limit.
        if (keys.side*request<=0.f || keys.gap>0.f) {
            keys.reversing = keys.side*request<0.f && keys.held>=.4f && keys.gap<=.1f;
            keys.held = 0.f;
        }
        keys.side = request;
        keys.gap = 0.f;
        keys.held = std::min(.5f,keys.held+dt);
        const float fine = std::lerp(.55f,std::lerp(.25f,.20f,glm::smoothstep(13.f,30.f,v)),balance);
        const float hold = glm::smoothstep(.15f,.21f,keys.held);
        if (!keys.reversing) input *= std::lerp(fine,1.f,hold);
    } else if (in.keys && request==0.f) {
        keys.reversing = false;
        keys.gap += dt;
        if (keys.gap>.1f) keys = {};
    } else keys = {};
    input*=bikeSteerGain(in,spec_.model,speed);
    // Keep a fifth of the contact budget for driving while under power.
    // The dry steering range already fits. On gravel the limit comes
    // earlier. A locked wheel, catch or unpowered turn retains full lock.
    if (!in.asphalt && in.throttle>0 && !in.brake && !in.handbrake && !rider_.slide && v>4.f) {
        const float cap=(1.f-kBikeDriveReserve)*kBikeLoose;
        const float limit=std::lerp(1.f,cap,balance);
        input=std::clamp(input,-limit,limit);
    }

    const float inertia = (spec_.mass / 288.f) * (spec_.wheelbase / 1.44f);
    const float bankRate = spec_.model==gen::Model::SuperBike ? 19.f : std::lerp(12.f,14.7f,glm::smoothstep(20.f,35.f,v));
    const float response = keys.reversing ? 24.f : std::lerp(17.f,bankRate,balance);
    const float rate = (in.keys ? response : 17.f) / std::sqrt(inertia);
    // Exact critically damped response for a constant handlebar force over dt.
    const float delta = rider_.pressure - input;
    const float impulse = rider_.rate + rate * delta;
    const float decay = std::exp(-rate * dt);
    rider_.pressure = input + (delta + impulse * dt) * decay;
    rider_.rate = (rider_.rate - rate * impulse * dt) * decay;

    const float lean = in.keys ? std::atan(rider_.pressure) : rider_.pressure*.49f;
    const float bank = .05f*glm::smoothstep(5.f,16.f,v*3.6f)+.95f*glm::smoothstep(17.f,30.f,v*3.6f);
    rider_.lean = lean * bank;
    const float turn = std::atan(curvature * rider_.pressure);
    const float direct = std::min(.86f*kMaxSteer,std::atan(curvature))*rider_.pressure;
    float target = in.keys ? std::lerp(direct,turn,balance)/kMaxSteer
                           : rider_.pressure * roadSteeringLimit(v, spec_.wheelbase);
    float barRate = std::lerp(5.f, keys.reversing ? 4.f : 2.f, balance);
    // A sliding front contact needs enough lock to point along its travel.
    // Only the rider steering into the skid can request this extra range.
    if (rider_.slide>0.f && speed>4.f) {
        const float front=rollingAngle(speed,0).value_or(0.f);
        const float rear=rollingAngle(speed,2).value_or(0.f);
        if (front*request>0.f && rear*request>0.f) {
            // Close the extra range as either wheel lines up. Holding a
            // key through recovery then returns to the ordinary lean.
            const float error=std::min(std::abs(front),std::abs(rear));
            const float amount=glm::smoothstep(.012f,.070f,error);
            const float lock=std::min(1.f,(error+.022f)/kMaxSteer);
            target=std::lerp(target,lock*request,amount);
        }
        barRate=9.f;
    }
    const float step = barRate * dt;
    steer_ += std::clamp(target - steer_, -step, step);
}

void Vehicle::moveRider(const DriveInput& in,float dt) {
    // Wheelies and stoppies own the pitch controls until touchdown.
    glm::vec2 target(0.f);
    if (!rider_.liftTime) {
        target.x=in.leanSide;
        target.y=in.pitch==BikePitch::Lower ? 1.f : in.pitch==BikePitch::Lift ? -1.f : 0.f;
        target/=std::max(1.f,glm::length(target));
    }
    if (wheelie()) rider_.shift.y=std::max(0.f,rider_.shift.y);
    rider_.priorShift=rider_.shift;
    rider_.shift=glm::mix(rider_.shift,target,1.f-std::exp(-11.f*dt));
    // Only the posture supported by the road can set pitch at takeoff.
    rider_.launchLean=!rider_.liftTime && !rider_.slide && !landed_ && wheelsOnGround() ? rider_.shift.y : 0.f;
}

void Vehicle::trimWheelie(const DriveInput& in, bool power, float dt, float& throttle) {
    const bool brake = serviceBrake_ || in.handbrake || in.throttle<0.f;
    if (brake || flat_[2] || in.pitch==BikePitch::Lower) rider_.landing=true;
    rider_.braked |= brake;
    // A tap still completes the initial pull. Releasing either control
    // trims the wheelie and pressing it again can catch the falling nose.
    const bool pull=power && in.pitch==BikePitch::Lift;
    if (pull) rider_.latched=in.pitch;
    if (rider_.liftTime<=.43f && !rider_.landing) {
        rider_.liftTarget=.38f*glm::smoothstep(0.f,.43f,rider_.liftTime);
    } else {
        // Radians per second. Full power reaches the balance limit in
        // about two seconds, even after regaining the throttle.
        float change = pull ? .67f : -1.55f;
        if (rider_.landing) change = rider_.braked ? -3.2f : -.95f;
        rider_.liftTarget=std::clamp(rider_.liftTarget+dt*change,0.f,1.43f);
    }
    // While raised, the rider keeps some drive on the rear tyre. A brake
    // overrides this, and the player's throttle takes over at touchdown.
    if (!rider_.lifted) return;
    if (brake) throttle=0.f;
    else if (rider_.landing || !pull) throttle=.28f;
}

// All bike torque curves retain 90% torque at redline, where power peaks.
// Use rated power per kg so a gear change cannot interrupt the pull.
// The current street bikes reach 153–386 W/kg and the supersport 628 W/kg.
static float wheelieLaunchSpeed(const gen::CarSpec& spec) {
    const float watts=.9f*spec.torqueNm*spec.maxRpm*(glm::two_pi<float>()/60.f);
    const float fraction=std::clamp((watts/spec.mass-400.f)/(625.f-400.f),0.f,1.f);
    return std::lerp(100.f,250.f,fraction)/3.6f;
}

void Vehicle::balanceBike(const DriveInput& in, float speed, float dt, float& throttle) {
    constexpr float hold = 1.10f, end = 1.75f;
    if (in.pitch != rider_.latched) rider_.latched = BikePitch::Neutral;
    const bool power = in.throttle >= .99f && !in.handbrake && !in.brake;
    const bool braking = serviceBrake_ && in.pitch == BikePitch::Lower;
    float& time = rider_.liftTime;
    if (time == 0.f) {
        if (in.pitch == BikePitch::Neutral || rider_.latched != BikePitch::Neutral ||
            flat_[0] || flat_[2] || wheelsOnGround()!=4 || std::abs(rider_.lean)>.22f) return;
        rider_.stoppie = in.pitch == BikePitch::Lower;
        if (rider_.stoppie ? (!braking || speed < 8.f) : (!power || speed < -.25f)) return;
        // A shift can briefly dip below the limit. Don't turn a rejected
        // pull into a delayed wheelie without a fresh press.
        // Allow for rounding when projecting velocity onto the bike axis.
        if (!rider_.stoppie && speed > wheelieLaunchSpeed(spec_)+1.e-5f) {
            rider_.latched=in.pitch;
            return;
        }
    }
    const float sign = rider_.stoppie ? -1.f : 1.f;
    const glm::vec3 forward = cur_.rot * glm::vec3(0, 0, 1);
    const float pitch = sign * std::asin(std::clamp(forward.y, -1.f, 1.f));
    if (time == 0.f) {
        if (std::abs(pitch) > .21f) return;
        rider_.latched = in.pitch;
        rider_.startPitch = pitch;
        rider_.liftCourse = glm::normalize(glm::vec3(forward.x,0.f,forward.z));
        rider_.lifted = rider_.landing = rider_.braked = false;
        rider_.liftTarget = 0.f;
    }
    const auto contact = [&](int pair) {
        return constraint_->GetWheel(pair)->HasContact() || constraint_->GetWheel(pair+1)->HasContact();
    };
    const int pivot = rider_.stoppie ? 0 : 2;
    const bool touching = contact(2-pivot);
    const glm::vec3 axis = cur_.rot * glm::vec3(-sign, 0, 0);
    const auto omega = toGlm(world_.bodies().GetAngularVelocity(body_));
    const float rate = glm::dot(omega, axis);
    const float arm = .5f * spec_.wheelbase;
    if (!contact(pivot) || (rider_.lifted && touching)) {
        // A hard, braked touchdown can unload the fork once. Rebound
        // about the rear tyre so the driven wheel stays on the road.
        if (rider_.braked && touching && contact(pivot) && rate<-.5f) {
            const float rebound = std::min(-2.5f*rate,2.4f);
            world_.bodies().AddLinearAndAngularVelocity(body_, JPH::Vec3(0,arm*rebound,0),toJolt(axis*rebound));
        }
        time=0.f;
        return;
    }
    if (!touching) rider_.lifted=true;
    time += dt;
    float target, ease = glm::smoothstep(0.f,.14f,time);
    if (rider_.stoppie) {
        if (time<hold && (!braking || speed<4.f))
            time=std::lerp(end-.08f,hold,std::min(time/.43f,1.f));
        if (time>=end) {
            time=0.f;
            return;
        }
        const float lift=glm::smoothstep(0.f,.43f,time)*(1.f-glm::smoothstep(hold,end-.08f,time));
        target=std::min(.44f,rider_.startPitch+.38f*lift);
        ease*=1.f-glm::smoothstep(end-.25f,end,time);
    } else {
        if (!rider_.lifted && time>.43f) { time=0.f; return; }
        trimWheelie(in,power,dt,throttle);
        // Start on the slope, then balance against gravity as the fork lifts.
        target=rider_.liftTarget+rider_.startPitch*(1.f-glm::smoothstep(.06f,.38f,rider_.liftTarget));
        // Let gravity finish the return, even if the road now slopes
        // down below the original takeoff angle.
        const float remaining=std::max(rider_.liftTarget,pitch-rider_.startPitch);
        if (rider_.lifted) ease*=glm::smoothstep(0.f,.05f,remaining);
    }
    if (rider_.lifted) {
        // Level about a horizontal axis. Using the pitched frame couples
        // roll into yaw on camber, and leaves a fast stoppie free to tip.
        const auto side=-sign*axis;
        const auto flat=glm::cross(side,glm::vec3(0,1,0));
        const auto* wheel=constraint_->GetWheel(constraint_->GetWheel(pivot)->HasContact() ? pivot : pivot+1);
        const float roll=glm::dot(side,toGlm(wheel->GetContactNormal()));
        const float balance = rider_.stoppie ? std::clamp(-80.f*roll-7.f*glm::dot(omega,flat),-8.f,8.f) :
            std::clamp(-35.f*side.y-4.f*glm::dot(omega,flat),-4.f,4.f);
        const float yaw=rider_.stoppie ? 0.f : std::clamp(-18.f*omega.y,-4.f,4.f);
        world_.bodies().AddTorque(body_,toJolt((flat*balance+glm::vec3(0,yaw,0))*(spec_.mass*std::cos(pitch))));
    }
    if (rider_.stoppie && speed>1.f) {
        // With the rear airborne there is no trailing contact to keep
        // the frame aligned behind the front tyre. Counter the yaw with
        // the rider's weight and bar pressure until the rear lands.
        const auto side = cur_.rot * glm::vec3(1,0,0);
        const float slip = std::atan2(glm::dot(velocity(),side), speed);
        // A single loaded front contact can pull to one side under
        // braking. Hold the approach heading until the rider steers.
        if (std::abs(in.steer)>.01f) rider_.liftCourse={};
        const float error=glm::dot(rider_.liftCourse,side);
        const float yaw = std::clamp(180.f*slip+100.f*error-24.f*omega.y,-10.f,10.f);
        world_.bodies().AddTorque(body_, JPH::Vec3(0,spec_.mass*yaw,0));
    }
    // Balance about the loaded tyre. Mirror the pitch axis for front
    // braking and account for the greater load transfer under braking.
    const float inertia = arm * arm + spec_.length * spec_.length / 12.f;
    const float support = 9.81f * (arm * std::cos(pitch) - .19f * std::sin(pitch)) - (rider_.stoppie ? 2.f : .8f);
    const float drive = support + inertia * (95.f * (target - pitch) - 17.f * rate);
    // As the nose rises, the rider and fairing present a larger area
    // above the rear contact. Drag then adds a nose-up pitching moment.
    const float exposed = rider_.stoppie ? 0.f : glm::smoothstep(.76f,1.26f,pitch);
    const float drag = resistanceForce(spec_,speed,false)*exposed*.8f;
    const float torque = spec_.mass * std::clamp(drive, -4.f, 14.f) * ease + drag;
    world_.bodies().AddTorque(body_, toJolt(axis * torque));
}

}
