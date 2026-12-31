#include "play.hpp"
#include "police/repair.hpp"

namespace {
police::Dollars proportional(police::Dollars value,double fraction) {
    return police::Dollars(std::llround(value*std::clamp(fraction,0.,1.)));
}
}

void Play::repair(JPH::BodyID body,glm::dvec3 where,police::Dollars estimate,police::Dollars value,bool automatic) {
    if (!player_ || health_<=0.f || spawnPending_ || body.IsInvalid()) return;
    auto& repairs=duty_.repairs;
    const auto cost=repairs.add(body.GetIndexAndSequenceNumber(),estimate,value);
    if (cost) offence(where,cost,0,automatic);
    repairs.prune([&](auto id){return world_.bodies().IsAdded(JPH::BodyID(id));});
}

void Play::damageCar(const phys::Vehicle& v,double fraction) {
    const auto value=police::vehiclePrice(v.spec().model);
    repair(v.id(),v.precisePosition(),proportional(value,fraction),value,false);
}

void Play::damageAircraft(const phys::Aircraft& a,double fraction) {
    const auto value=police::aircraftPrice(a.craft());
    repair(a.id(),a.precisePosition(),proportional(value,fraction),value,a.craft()==gen::Craft::PoliceHeli);
}

phys::Vehicle* Play::carTarget(JPH::BodyID id) {
    if (auto* v=cars_.target(id)) return v;
    std::vector<phys::Vehicle*> traffic;
    traffic_.vehicles(traffic);
    for (auto* v:traffic) if (v->id()==id) return v;
    return nullptr;
}

void Play::crashCosts() {
    const auto* driver=cars_.driven();
    if (!driver || !driving()) return;
    for (const auto& crash:kicks_.crashes()) {
        if (crash.speed<=4.f || (crash.a!=driver->id() && crash.b!=driver->id())) continue;
        const auto fraction=(crash.speed-4.f)/Cars::kWreck;
        damageCar(*driver,fraction);
        const auto other=driver->id()==crash.a ? crash.b : crash.a;
        if (patrols_.hit(other,fraction,{},true)) continue;
        if (!other.IsInvalid() && (world_.userData(other)&phys::tag::kKind)==phys::tag::kCar)
            if (auto* target=carTarget(other)) damageCar(*target,fraction);
    }
}

void Play::bulletHit(JPH::BodyID id, glm::vec3 point, glm::vec3 dir, const weapons::Spec& spec,bool player) {
    if (!spec.joules) return;
    if (patrols_.hit(id,double(spec.joules)/phys::Vehicle::kIgniteJ,dir,player)) return;
    auto* vehicle=carTarget(id);
    if (!vehicle) return;
    vehicle->bulletHit(spec.joules);
    if (player) damageCar(*vehicle,double(spec.joules)/phys::Vehicle::kIgniteJ);
    world_.bodies().AddImpulse(vehicle->id(), phys::toJolt(dir * (kShotImpulse * 20.f * spec.oomph)),
                               JPH::RVec3(point.x,point.y,point.z));
    if (vehicle->impactJoules()>=phys::Vehicle::kIgniteJ) cars_.ignite(vehicle->id(),traffic_);
}

void Play::rocketBurst(glm::vec3 at,JPH::BodyID direct,bool player) {
    // Resolve the struck body before waking the surrounding parked cars.
    // Promotion from a parking slot replaces its Jolt body and ID.
    if (!direct.IsInvalid()) {
        if (auto* v=carTarget(direct)) {
            damageCar(*v,1.);
            cars_.ignite(v->id(),traffic_,true);
        }
    }
    // Neighbours catch fire on the ordinary fuse. Only a crater removes
    // the parking slots from the generated scene permanently.
    cars_.wakeInBlast(at,kBlastReach,false);
    igniteNear(at,5.5f,true,false,player);
    blastWave(at,Explosion::Normal,player);
}

void Play::strikePad(const town::Precinct& site,int pad,double fraction) {
    const auto at=site.pad(pad);
    const auto value=police::aircraftPrice(gen::Craft::PoliceHeli);
    const auto key=police::Pad{site.seed,pad};
    const auto now=duty_.record.history().clock;
    const auto repair=duty_.hangar.damage(key,proportional(value,fraction),now);
    if (!repair) return;
    offence(at,repair,0,true);
    if (!duty_.hangar.available(key,now)) {
        particles_.burst(at);
        reportBlast(at,false);
    }
}

bool Play::strikeParked(JPH::BodyID body,double fraction) {
    for (const auto& [key,cell]:cells_) {
        if (!cell.pads.site) continue;
        if (const int pad=cell.pads.index(body);pad>=0) {
            strikePad(*cell.pads.site,pad,fraction);
            return true;
        }
    }
    return false;
}

void Play::strikeAircraft(glm::vec3 at,float radius,JPH::BodyID direct) {
    for (const auto* aircraft:planes_.blast(at,radius,direct)) damageAircraft(*aircraft,1.);
    for (const auto& site:plan_.precincts()) {
        if (!site.headquarters) continue;
        for (int pad:{0,1}) if (patrolParked(site,pad) && glm::distance(site.pad(pad),glm::dvec3(at))<radius+2.)
            strikePad(site,pad,1.);
    }
    if (!direct.IsInvalid()) strikeParked(direct,1.);
}
