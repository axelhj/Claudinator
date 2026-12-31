#pragma once

#include "air_round.hpp"
#include "daylight.hpp"
#include "facade_light.hpp"
#include "fence_draw.hpp"
#include "military_draw.hpp"
#include "replay_audio.hpp"
#include "replay_follow.hpp"
#include "replay_room.hpp"
#include "bushes.hpp"
#include "smoke.hpp"
#include "vehicle_draw.hpp"
#include "weapons.hpp"

#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <deque>
#include <span>
#include <vector>

namespace replay {

struct Impact {
    double time;
    glm::dvec3 at;
    weapons::AirWeapon weapon;
    bool major() const { return weapon != weapons::AirWeapon::Cannon; }
};

struct Frame {
    double time = 0., water = 0., smokeTime = 0.;
    Subject subject;
    Motion motion;
    Room room;
    phys::PlantBends bends;
    std::vector<BoatWake> wake;
    bool playerShown=false;
    dayclock::Light light{};
    std::vector<VehicleDraw> cars;
    std::vector<AircraftDraw> planes;
    std::vector<TrainDraw> trains;
    std::vector<BoatDraw> boats;
    std::vector<weapons::Draw> weapons;
    std::vector<weapons::Table> tables;
    std::vector<MilitaryDraw> military;
    std::vector<glm::dvec3> hidden;
    std::vector<fx::Particle> particles;
    std::vector<smoke::Source> smoke;
    std::vector<phys::FenceDraw> panels;
    std::vector<phys::FenceHole> holes;
    std::vector<fire::FacadeLight> facades;
    std::vector<int> variants;
    std::vector<glm::dvec3> feet;
    std::vector<glm::mat4> joints;
    std::vector<weapons::AirHit> contacts;

    // A lift teleports all the way to its destination. Retain the last
    // view of the old landing and the first pose on the new one. An
    // ordinary step across a storey boundary stays continuous.
    bool cutTo(const Frame& next) const {
        return !subject.follows(next.subject) || (subject.inside && room.floor!=next.room.floor &&
                                                  std::abs(subject.at.y-next.subject.at.y)>1.6);
    }

    std::size_t bytes() const {
        const auto count=[](const auto&... a){ return ((a.capacity()*sizeof(a[0])) + ...); };
        return sizeof(*this)+count(cars,planes,trains,boats,weapons,tables,military,hidden,wake,bends.bushes,bends.vehicles,
                                   particles,smoke,panels,holes,facades,variants,feet,joints,contacts);
    }
};

// Interpolate rigid rotations on the shortest arc. Scaled meshes
// (e.g. retracting landing gear) need their scale preserved. The last
// row carries tyre deformation in some wheel joints, keep it discrete.
inline void blendPose(glm::mat4& a,const glm::mat4& b,float mix) {
    if (mix<=0.f || a==b || a[3].w!=b[3].w) return;
    const auto linear=[&](int i) {
        const auto v=glm::mix(glm::vec3(a[i]),glm::vec3(b[i]),mix);
        a[i]=glm::vec4(v,a[i].w);
    };
    linear(3);
    const glm::mat3 u(a),v(b);
    if (u==v) return;
    if (std::abs(glm::determinant(u)-1.f)<.001f && std::abs(glm::determinant(v)-1.f)<.001f) {
        const auto m=glm::mat3_cast(glm::slerp(glm::quat_cast(u),glm::quat_cast(v),mix));
        for (int i=0;i<3;++i) a[i]=glm::vec4(m[i],a[i].w);
    } else for (int i=0;i<3;++i) linear(i);
}

struct Sample {
    const Frame& a;
    const Frame& b;
    double mix, time;

    Subject subject() const { return a.cutTo(b) ? a.subject : a.subject.interpolate(b.subject,mix,b.time-a.time); }
    double water() const { return glm::mix(a.water,b.water,mix); }

    // Discrete state (a wreck, a new blast, a missing vehicle) belongs to
    // the earlier sample until contact. Never blend across a despawn.
    void interpolate(Frame& out) const {
        out=a;
        out.subject=subject();
        // Keep the original frame untouched. First person cabins hide
        // roofs, riders and windscreens that an exterior camera needs.
        for (auto& plane:out.planes) plane.cockpit=false;
        for (auto& car:out.cars) car.cockpit=false;
        for (auto& boat:out.boats) boat.cockpit=false;
        for (auto& train:out.trains) train.cockpit=false;
        if (a.cutTo(b)) return;
        const double elapsed=time-a.time;
        const float amount=float(mix);
        out.motion.interpolate(b.motion,amount,b.time-a.time);
        const auto move=[&](auto& p,const auto& q,double speed) {
            if (glm::distance(p,q)>speed*(b.time-a.time)+.25) return false;
            p=glm::mix(p,q,mix);
            return glm::distance(p,out.subject.at)<160.;
        };
        const auto pose=[&](auto& d,const auto& next) {
            for (std::size_t j=0;j<d.joints.size();++j) blendPose(d.joints[j],next.joints[j],amount);
        };
        for (std::size_t i=0;i<out.planes.size();++i) {
            auto& d=out.planes[i];
            if (i<b.planes.size() && d.craft==b.planes[i].craft && move(d.origin,b.planes[i].origin,625.))
                pose(d,b.planes[i]);
        }
        for (std::size_t i=0;i<std::min(out.cars.size(),b.cars.size());++i) {
            auto& d=out.cars[i];
            const auto& next=b.cars[i];
            if (d.model==next.model && d.paint==next.paint && move(d.origin,next.origin,125.)) {
                pose(d,next);
                d.sway=glm::mix(d.sway,next.sway,amount);
                if (d.burnAge>=0.f && next.burnAge>=0.f) d.burnAge=glm::mix(d.burnAge,next.burnAge,amount);
                d.steer=glm::mix(d.steer,next.steer,amount);
                d.riderShift=glm::mix(d.riderShift,next.riderShift,amount);
                for (std::size_t j=0;j<d.doors.size();++j) d.doors[j]=glm::mix(d.doors[j],next.doors[j],amount);
            }
        }
        for (std::size_t i=0;i<std::min(out.military.size(),b.military.size());++i) {
            auto& d=out.military[i];
            if (d.kind==b.military[i].kind && d.key==b.military[i].key)
                move(d.at,b.military[i].at,275.);
        }
        for (std::size_t i=0;i<std::min(out.boats.size(),b.boats.size());++i) {
            auto& d=out.boats[i];
            const auto& next=b.boats[i];
            if (d.seed==next.seed && d.kind==next.kind && move(d.origin,next.origin,50.)) {
                blendPose(d.rotation,next.rotation,amount);
                d.sailAngle=glm::mix(d.sailAngle,next.sailAngle,amount);
            }
        }
        for (std::size_t i=0;i<std::min(out.trains.size(),b.trains.size());++i) {
            auto& d=out.trains[i];
            if (d.local==b.trains[i].local && move(d.origin,b.trains[i].origin,130.)) pose(d,b.trains[i]);
        }
        const auto stride=out.feet.empty() ? 0u : out.joints.size()/out.feet.size();
        const bool sameRig=stride*out.feet.size()==out.joints.size() && stride*b.feet.size()==b.joints.size();
        for (std::size_t i=0;i<std::min({out.feet.size(),b.feet.size(),out.variants.size(),b.variants.size()});++i) {
            if (out.variants[i]!=b.variants[i] || (i==0 && out.playerShown!=b.playerShown)) continue;
            if (move(out.feet[i],b.feet[i],120.) && sameRig)
                for (auto j=i*stride;j<(i+1)*stride;++j) blendPose(out.joints[j],b.joints[j],amount);
        }
        for (std::size_t i=0;i<std::min({out.holes.size(),b.holes.size(),out.panels.size(),b.panels.size()});++i) {
            if (out.holes[i].a!=b.holes[i].a || out.holes[i].b!=b.holes[i].b) continue;
            auto& panel=out.panels[i];
            move(panel.origin,b.panels[i].origin,100.);
            panel.rot=glm::mat4_cast(glm::slerp(glm::quat_cast(panel.rot),
                                                glm::quat_cast(b.panels[i].rot),float(mix)));
        }
        for (std::size_t i=0;i<out.weapons.size();++i) {
            auto& d=out.weapons[i];
            if (i<b.weapons.size() && d.id==b.weapons[i].id && d.visual==b.weapons[i].visual &&
                glm::distance(d.at,b.weapons[i].at)<1300.*(b.time-a.time)+.25) {
                move(d.at,b.weapons[i].at,1300.);
                continue;
            }
            if (d.id!=weapons::Id::Count) continue;
            for (const auto& hit:b.contacts)
                if (d.visual==weapons::airVisual(hit.weapon)) { move(d.at,hit.at,1300.); break; }
        }
        for (auto& p:out.particles) {
            if (p.kind==fx::Kind::Signal) {
                // A fresh light is emitted at the projectile each frame.
                // Its phase is flight time, so it remains identifiable
                // when smoke, impacts or a second flare reorder the list.
                const double dt=b.time-a.time;
                double best=90.*dt+.1;
                const fx::Particle* signal=nullptr;
                for (const auto& next:b.particles) {
                    if (next.kind!=fx::Kind::Signal || std::abs(next.phase-p.phase-dt)>.001) continue;
                    const double gap=glm::distance(p.pos,next.pos);
                    if (gap>=best) continue;
                    signal=&next;
                    best=gap;
                    if (best==0.) break;
                }
                if (signal) {
                    p.pos=glm::mix(p.pos,signal->pos,mix);
                    p.phase=glm::mix(p.phase,signal->phase,amount);
                    p.shade=glm::mix(p.shade,signal->shade,amount);
                }
                continue;
            }
            if (p.kind!=fx::Kind::Skid) p.pos+=glm::dvec3(p.vel)*elapsed;
            p.age=std::min(p.life,p.age+float(elapsed));
        }
        out.smokeTime=glm::mix(a.smokeTime,b.smokeTime,mix);
    }
};

class Tape {
    std::deque<Frame> frames_;
    std::vector<Impact> impacts_;
    std::vector<Sound> sounds_;
    std::size_t bytes_=0;
    double next_=0.;
    bool tail_=false;

    void evict(std::size_t i) {
        bytes_-=frames_[i].bytes();
        frames_.erase(frames_.begin()+i);
    }
public:
    static constexpr double length=15., step=1./24.;
    static constexpr std::size_t budget=160u<<20;

    bool empty() const { return frames_.empty(); }
    double last() const { return empty() ? 0. : frames_.back().time; }
    double first() const { return empty() ? 0. : std::max(frames_.front().time,last()-length); }
    std::size_t size() const { return frames_.size(); }
    std::size_t bytes() const { return bytes_; }
    const auto& sounds() const { return sounds_; }
    void sound(Sound s) { sounds_.push_back(s); }

    void push(Frame&& frame,std::span<const weapons::AirHit> hits={}) {
        const double t=frame.time;
        if (!empty() && t<=last()) return;
        for (const auto& hit:hits) impacts_.push_back({t,hit.at,hit.weapon});
        frame.contacts.assign(hits.begin(),hits.end());
        // Retain both sides of a boarding or doorway cut, plus the
        // newest live sample between regular 24 Hz recording ticks.
        const bool changed=!empty() && frames_.back().cutTo(frame);
        if (tail_ && !changed) evict(frames_.size()-1);
        tail_=!empty() && t<next_ && hits.empty() && !changed;
        if (t>=next_ || empty()) next_=(std::floor(t/step)+1.)*step;
        frames_.push_back(std::move(frame));
        bytes_+=frames_.back().bytes();
        while (size()>2 && frames_[1].time<=t-length) evict(0);
        while (bytes_>budget && size()>2) {
            std::size_t best=1;
            double gap=1e30;
            for (std::size_t i=1;i+1<size();++i) {
                const auto& f=frames_[i];
                const bool cut=f.cutTo(frames_[i+1]) || f.cutTo(frames_[i-1]);
                const double span=frames_[i+1].time-frames_[i-1].time+(f.contacts.empty() && !cut ? 0. : 100.);
                if (span<gap) { gap=span; best=i; }
            }
            evict(best);
        }
        const auto trim=[t](auto& v) {
            const auto cut=std::lower_bound(v.begin(),v.end(),t-length,[](auto& e,double x){return e.time<x;});
            v.erase(v.begin(),cut);
        };
        trim(impacts_);
        trim(sounds_);
    }

    Sample sample(double time) const {
        const double t=std::clamp(time,first(),last());
        const auto next=std::upper_bound(frames_.begin(),frames_.end(),t,
            [](double x,const Frame& f){return x<f.time;});
        const auto& a=*std::prev(next);
        if (next==frames_.end()) return {a,a,0.,t};
        return {a,*next,(t-a.time)/(next->time-a.time),t};
    }

    std::vector<double> slowTimes() const {
        std::vector<double> times;
        for (const auto& hit:impacts_) if (hit.major()) times.push_back(hit.time);
        return times;
    }

    const Impact* focus(double time) const {
        const Impact* best=nullptr;
        for (const auto& hit:impacts_)
            if (!best || (hit.major()!=best->major() ? hit.major() :
                std::abs(time-hit.time)<std::abs(time-best->time))) best=&hit;
        return best;
    }
};

}
