#include "police/patrols.hpp"
#include "play.hpp"

namespace police {

void Patrols::damage(Patrol& u,double fraction,bool player) {
    if (u.disabled || fraction<=0.) return;
    const double change=std::min(1.-u.damage,fraction);
    u.damage+=change;
    const auto price=u.air() ? aircraftPrice(gen::Craft::PoliceHeli) : vehiclePrice(u.model());
    auto amount=Dollars(std::llround(u.damage*price))-Dollars(std::llround((u.damage-change)*price));
    if (u.air() && u.pad.site) {
        auto& hangar=p_.duty_.hangar;
        amount=hangar.damage(u.pad,amount,now());
        if (hangar.replacing(u.pad,now())) u.damage=1.;
    }
    if (player && amount) p_.offence(u.at,amount,0,true);
    if (u.damage<.99999) {
        if (u.car) u.car->bulletHit(int(phys::Vehicle::kIgniteJ*change));
        return;
    }
    u.disabled=true;
    u.disabledAt=now();
    u.spotted=false;
    u.expires=now()+18.;
    p_.particles_.burst(u.at);
    p_.reportBlast(u.at,false);
    if (u.car && u.officers.empty()) {
        walkOut(u,u.at);
        for (auto& o:u.officers) o->fall(*p_.people_,{0,2,0});
    }
}

bool Patrols::hit(JPH::BodyID id,double severity,glm::vec3 impulse,bool player) {
    if (id.IsInvalid()) return false;
    for (auto& u:units_) {
        if (u.aircraft==id || (u.car && u.car->id()==id)) {
            damage(u,severity,player);
            return true;
        }
        for (auto& o:u.officers) {
            if (o->doll || o->body!=id) continue;
            if (player) p_.offence(o->feet,0,5000,true);
            o->fall(*p_.people_,impulse);
            return true;
        }
    }
    return false;
}

void Patrols::blast(glm::dvec3 at,double radius,bool player) {
    for (auto& u:units_) {
        if ((u.car || u.air()) && glm::distance(u.at,at)<radius) damage(u,1.,player);
        for (auto& o:u.officers) {
            const auto d=o->feet-at;
            if (o->doll || glm::length(d)>=radius) continue;
            if (player) p_.offence(o->feet,0,5000,true);
            o->fall(*p_.people_,glm::vec3(d)*(9.f/float(radius))+glm::vec3(0,4,0));
        }
    }
}

}
