#include "play.hpp"
#include "water_surface.hpp"
#include "road_surface.hpp"

#include <glm/gtc/constants.hpp>

// Replace the physics body, retaining the parking slot and its visibility
// bookkeeping. A streamed-out vehicle may have no body left to replace.
void Cars::respawn(JPH::BodyID old,gen::Model model,glm::vec3 paint,glm::dvec3 at,float yaw) {
    const auto spec=gen::carSpec(model,paint);
    auto pose=JPH::Quat::sRotation(JPH::Vec3::sAxisY(),yaw);
    // Pitch the wheelbase to the grade so the fresh nose clears the hill.
    const auto sample=[&](double d) {
        return world_.groundBelow(at.x+d*std::sin(yaw),at.z+d*std::cos(yaw),at.y+1.5,at.y-1.5);
    };
    const float front=sample(.5*spec.wheelbase),rear=sample(-.5*spec.wheelbase);
    if (std::min(front,rear)>at.y-1.45 && std::abs(front-rear)<spec.wheelbase*.35f)
        pose=pose*JPH::Quat::sRotation(JPH::Vec3::sAxisX(),std::atan2(rear-front,spec.wheelbase));
    auto fresh=std::make_unique<phys::Vehicle>(world_,spec,at,pose);
    for (auto& d:driven_) if (d.vehicle->id()==old && d.model==model) {
        d.vehicle=std::move(fresh);
        d.damage=d.tipped=0.f;
        d.smoke=-1.f;
        d.burnt=false;
        driving_=int(&d-driven_.data());
        return;
    }
    adopt(std::move(fresh),model,paint);
}

void Planes::respawn(JPH::BodyID old,gen::Craft type,glm::dvec3 at,float yaw,bool airborne) {
    auto fresh=std::make_unique<phys::Aircraft>(world_,type,plan_.island(),at,yaw);
    if (airborne) fresh->teleport(at);
    boardingDoor_=fresh->spec().door;
    input_={};
    camSnap_=true;
    lookYaw_=lookPitch_=lookHold_=0.f;
    for (auto& plane:planes_) if (plane.craft->id()==old && plane.craft->craft()==type) {
        plane.craft=std::move(fresh);
        plane.playerCrash=plane.reported=false;
        flown_=int(&plane-planes_.data());
        return;
    }
    flown_=int(planes_.size());
    planes_.push_back({std::move(fresh),at});
}

std::size_t sea::Boats::drivenSlot() const {
    for (std::size_t i=0;i<slots_.size();++i)
        if (slots_[i].body.get()==driven_) return i;
    return slots_.size();
}

void sea::Boats::respawn(std::size_t index,gen::BoatKind kind,std::uint64_t seed,glm::dvec3 at,float yaw) {
    auto fresh=std::make_unique<phys::Boat>(world_,kind,at,yaw);
    driven_=fresh.get();
    Slot s{kind,seed,{at.x,at.z},{std::sin(yaw),std::cos(yaw)},std::move(fresh)};
    if (index<slots_.size()) slots_[index]=std::move(s);
    else slots_.push_back(std::move(s));
}

void Play::rememberVehicle() {
    if (const auto* v=cars_.driven()) {
        last_.kind=LastVehicle::Road;
        last_.body=v->id();
        last_.model=cars_.drivenModel();
        last_.paint=cars_.drivenPaint();
    } else if (const auto* v=plane()) {
        last_.kind=LastVehicle::Air;
        last_.body=v->id();
        last_.craft=v->craft();
    } else if (const auto* v=boat()) {
        last_.kind=LastVehicle::Water;
        last_.boat=v->kind();
        last_.berth=boats_.drivenSlot();
        last_.seed=boats_.seedAt(last_.berth);
    }
}

bool Play::hijackBoat() {
    if (!boats_.hijack(waterTime_.value_or(float(time_)))) return false;
    rememberVehicle();
    return true;
}

bool RoadRecovery::matches(const phys::Vehicle& car) const { return body_==car.id().GetIndexAndSequenceNumber(); }

void RoadRecovery::rebind(const phys::Vehicle& car) { body_=car.id().GetIndexAndSequenceNumber(); }

void RoadRecovery::update(const town::Plan& plan,const phys::Vehicle& car,double time) {
    if (!matches(car)) {
        *this={};
        rebind(car);
    }
    if (time<next_) return;
    next_=time+.095;
    const auto at=car.precisePosition();
    const auto body=glm::mat3(car.body(1.f));
    const glm::dvec2 p(at.x,at.z);
    const auto onRoad=[&] {
        if (car.bikeDown() || car.wheelsOnGround()<2 || body[1].y<.85f || std::abs(body[2].y)>.42f) return false;
        if (std::abs(glm::dot(car.velocity(),body[0]))>2.f+.14f*std::abs(car.forwardSpeed())) return false;
        for (const auto& ref:plan.roadsNear(grid::cellAt(p.x,p.y),12).roads) {
            const auto& road=*ref.road;
            for (std::size_t k=1;k<road.pts.size();++k) {
                if (town::segmentDistance(p,road.pts[k-1],road.pts[k])>.5*road.width-.35) continue;
                const auto& net=plan.roads();
                const bool permanent=ref.seedId<net.roads.size() && &net.roads[ref.seedId]==&road;
                const double y=permanent ? town::surfaceHeight(plan.island(),net,int(ref.seedId),p) :
                    road.grade ? road.gradeAt(town::arcLength(road,p)) : town::roadHeight(plan.island(),p);
                if (std::abs(y-at.y)<1.4) return true;
            }
        }
        return plan.trackDistance(p,town::kTrackHalf)<town::kTrackHalf-.35 &&
               std::abs(at.y-plan.island().ground(p))<1.4;
    };
    if (onRoad()) observe(time,Pose{at,body[2]});
    else observe(time,std::nullopt);
}

bool Play::recoverVehicle() {
    if (!driving() || spawnPending_ || !recovery_.safe || !recovery_.matches(*car())) return false;
    const auto saved=*recovery_.safe;
    spawn({saved.position.x,saved.position.z},std::atan2(saved.forward.x,-saved.forward.z));
    recovery_.pending=saved;
    mapArrival_=arrival_=true;
    drive_={};
    aiming_=false;
    return true;
}

bool Play::respawnVehicle() {
    if (!player_ || spawnPending_ || boarding() || down() || riding()) return false;
    rememberVehicle();
    if (last_.kind==LastVehicle::None) return false;
    auto at=travelPosition();
    float angle=glm::pi<float>()-yaw();
    if (driving()) angle=glm::pi<float>()-car()->heading();
    if (boating()) angle=glm::pi<float>()-boat()->heading();
    if (flying()) {
        const auto forward=plane()->forward();
        angle=std::atan2(forward.x,forward.z);
    }
    const auto floor=world_.groundBelow(at.x,at.z,float(at.y)+1.2f,float(at.y)-5.f);
    const bool airborne=at.y-floor>3.;
    if (!airborne) at.y=double(floor)+.055;
    clearBoarding();
    if (last_.kind==LastVehicle::Road) {
        cars_.respawn(last_.body,last_.model,last_.paint,at,angle);
        board_=boarding::Sequence::seated(last_.model);
    } else if (last_.kind==LastVehicle::Air) {
        planes_.respawn(last_.body,last_.craft,at,angle,airborne);
        if (gen::armed(last_.craft)) outfit_=People::kPilot;
    } else {
        const glm::dvec2 p(at.x,at.z);
        const auto water=sea::surface(plan_.island(),p,waterTime_.value_or(float(time_)));
        at.y=std::max(double(water),at.y);
        boats_.respawn(last_.berth,last_.boat,last_.seed,at,angle);
    }
    rememberVehicle();
    player_->teleport(at);
    carCam_.select(carCam_.view);
    descent_={};
    climb_.reset();
    drive_={};
    aiming_=false;
    return true;
}
