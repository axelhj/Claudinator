#include "police/patrols.hpp"
#include "police/livery.hpp"
#include "play.hpp"
#include "anim/mount.hpp"
#include "gen/cinders.hpp"

#include <algorithm>

namespace police {
namespace {
glm::mat4 flightBody(const Patrol& u) {
    const auto flat=glm::dvec2(u.velocity.x,u.velocity.z);
    const auto angle=float(std::atan2(u.heading.x,u.heading.y));
    return glm::rotate(glm::rotate(glm::mat4(1),angle,glm::vec3(0,1,0)),float(.0025*glm::length(flat)),glm::vec3(1,0,0));
}
}

void Patrols::aircraft(std::vector<AircraftDraw>& out) const {
    for (const auto& u:units_) {
        if (!u.air() || u.disabled) continue;
        auto& d=out.emplace_back();
        d.origin=u.at;
        d.craft=gen::Craft::PoliceHeli;
        const auto axis=glm::vec3(0,1,0);
        const auto body=flightBody(u);
        d.joints.fill(body);
        const auto hub=gen::craftSpec(d.craft).prop;
        d.joints[1]=glm::translate(glm::rotate(glm::translate(body,hub),u.rotor,axis),-hub);
    }
}


glm::vec3 Patrol::paint() const {
    return kind==Unit::Van ? livery::navy : livery::white;
}

void Patrols::fires(std::vector<fx::Source>& out) const {
    for (const auto& u:units_) if (u.car && u.disabled) {
        const float amount=gen::cinders::smoke(u.burnAge(now()));
        if (amount>0.f) out.push_back({u.car->precisePosition()+glm::dvec3(0,.71,0),u.car->velocity(),amount,0.f});
    }
}

void Patrols::vehicles(std::vector<VehicleDraw>& out) const {
    const auto alpha=p_.world_.alpha();
    for (const auto& u:units_) if (u.car) {
        auto& d=out.emplace_back();
        d.patrol=true;
        const auto& car=*u.car;
        d.model=u.model();
        d.paint=u.paint();
        d.burnt=u.disabled;
        if (u.disabled) d.burnAge=u.burnAge(now());
        d.origin=car.precisePosition(alpha);
        d.joints[0]=car.body(alpha,d.origin);
        d.joints[0][3]={0,0,0,1};
        car.wheelJoints(d.joints[0],&d.joints[1]);
        d.sway=car.renderSway();
        d.steer=car.steering();
        d.doors[0]=u.door;
        d.doors[1]=u.kind==Unit::Van ? u.door : 0;
        d.speedKph=glm::length(car.velocity())*3.6f;
        d.rider=gen::isBike(d.model) && !d.burnt && u.officers.empty() &&
            glm::distance(d.origin,player_)>Play::kDriversShown;
        if ((u.spotted || u.leaveAt>now()) && !d.burnt) d.flash=int(now()*4.6+u.slot)%2;
    }
}

void Patrols::people(std::vector<int>& looks,std::vector<glm::dvec3>& feet,std::vector<glm::mat4>& joints) const {
    std::vector<glm::mat4> one,nodes;
    const auto alpha=p_.world_.alpha();
    for (const auto& u:units_) {
        if (u.air() && !u.disabled && glm::distance(u.at,player_)<=150.) {
            const auto eye=gen::craftSpec(gen::Craft::PoliceHeli).eye;
            const auto body=flightBody(u);
            const auto pilot=People::kPilot;
            const auto& pose=p_.sitting(pilot).nodes;
            const auto face=glm::rotate(body,3.14159265f,glm::vec3(0,1,0));
            const glm::vec4 head(eye.x,eye.y-.08f,eye.z-.09f,1);
            const glm::vec3 offset(body*head-face*pose[anim::bone::Head][3]);
            looks.push_back(pilot);
            feet.push_back(u.at+glm::dvec3(offset));
            anim::skinMatrices(p_.people_->rig(pilot),pose,face,one);
            joints.insert(joints.end(),one.begin(),one.end());
            joints.push_back(glm::mat4(0.f));
        }
        if (u.car && !(u.returning && u.atStation) && u.active() && u.officers.empty() && glm::distance(u.at,player_)<=Play::kDriversShown) {
            const SeatFrame frame(*u.car,alpha);
            const int id=u.uniform();
            looks.push_back(id);
            if (gen::isBike(u.model())) {
                feet.push_back(frame.at());
                anim::mount::draw(p_.people_->rig(id),p_.people_->look(id).build,u.model(),
                                  frame.body,1.f,0.f,u.car->steering(),joints);
            } else p_.atWheel(u.model(),u.car->steering(),id,frame,feet.emplace_back(),joints);
        }
        for (const auto& member:u.officers) {
            const auto& o=*member;
            one.clear();
            looks.push_back(o.look);
            if (o.doll) {
                const auto at=o.doll->preciseHips();
                feet.push_back(at);
                o.doll->nodes(nodes,at);
                for (const auto& j:p_.people_->rig(o.look).joints) one.push_back(nodes[j.node]*j.inverseBind);
                one.push_back(glm::mat4(0.f));
            } else {
                feet.push_back(o.feet);
                o.animator.skin(o.yaw,one);
                one.back()=glm::mat4(0.f);
            }
            joints.insert(joints.end(),one.begin(),one.end());
        }
    }
}

void Patrols::weapons(std::vector<weapons::Draw>& out) const {
    std::vector<glm::mat4> joints;
    for (const auto& u:units_) if (u.spotted) for (const auto& member:u.officers) {
        const auto& o=*member;
        if (o.doll) continue;
        joints.clear();
        o.animator.skin(o.yaw,joints);
        out.push_back({o.weapon,o.feet,joints.back()});
    }
}

Signals Patrols::signals() const {
    Signals nearest{};
    std::array<double,2> range{400.,750.};
    for (const auto& u:units_) {
        if (u.disabled || !u.active() || (!u.air() && (!u.car || (!u.spotted && u.leaveAt<=now())))) continue;
        const unsigned i=u.air() ? 1 : 0;
        const double distance=glm::distance(player_,u.at);
        if (distance>=range[i]) continue;
        range[i]=distance;
        const float gain=u.air() ? .75f : u.officers.empty() ? .78f : .27f;
        nearest[i]={u.id,u.at,gain,u.kind==Unit::Motorcycle};
    }
    return nearest;
}

void Patrols::obstacles(std::vector<traffic::Obstacle>& out) const {
    for (const auto& u:units_) {
        if (u.car) {
            const auto h=u.car->spec().half;
            const auto v=u.car->velocity();
            out.push_back({{u.at.x,u.at.z},u.heading,{v.x,v.z},h.z,h.x,float(u.at.y)});
        }
        for (const auto& o:u.officers) if (!o->doll)
            out.push_back({{o->feet.x,o->feet.z},glm::vec2(o->direction),{},.3f,.3f,float(o->feet.y)});
    }
}

}
