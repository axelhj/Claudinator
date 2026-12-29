#pragma once

#include "air_round.hpp"
#include "daylight.hpp"
#include "facade_light.hpp"
#include "fence_draw.hpp"
#include "military_draw.hpp"
#include "replay_audio.hpp"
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

// Reuse the live renderer's draw lists. Never retain a Game, physics body,
// renderer resource or pointer into a streamed cell in a recorded frame.
struct Frame {
    double time = 0., water = 0., smokeTime = 0.;
    glm::dvec3 aircraft{};
    glm::vec3 forward{0,0,-1};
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

    std::size_t bytes() const {
        const auto count=[](const auto&... a){ return ((a.capacity()*sizeof(a[0])) + ...); };
        return sizeof(*this)+count(cars,planes,trains,boats,weapons,tables,military,hidden,
                                   particles,smoke,panels,holes,facades,variants,feet,joints,contacts);
    }
};

struct Sample {
    const Frame& a;
    const Frame& b;
    double mix, time;

    glm::dvec3 aircraft() const { return glm::mix(a.aircraft,b.aircraft,mix); }
    double water() const { return glm::mix(a.water,b.water,mix); }

    // Discrete state (a wreck, a new blast, a missing vehicle) belongs to
    // the earlier sample until contact. Never blend across a despawn.
    void interpolate(Frame& out) const {
        out=a;
        const double elapsed=time-a.time;
        const auto move=[&](auto& p,const auto& q,double speed) {
            if (glm::distance(p,q) <= speed*(b.time-a.time)+.25) p=glm::mix(p,q,mix);
        };
        for (std::size_t i=0;i<out.planes.size();++i) {
            auto& d=out.planes[i];
            d.cockpit=false;
            if (i<b.planes.size() && d.craft==b.planes[i].craft)
                move(d.origin,b.planes[i].origin,625.);
        }
        for (std::size_t i=0;i<std::min(out.cars.size(),b.cars.size());++i) {
            auto& d=out.cars[i];
            if (d.model==b.cars[i].model && d.paint==b.cars[i].paint)
                move(d.origin,b.cars[i].origin,125.);
        }
        for (std::size_t i=0;i<std::min(out.military.size(),b.military.size());++i) {
            auto& d=out.military[i];
            if (d.kind==b.military[i].kind && d.key==b.military[i].key)
                move(d.at,b.military[i].at,275.);
        }
        for (std::size_t i=0;i<std::min(out.boats.size(),b.boats.size());++i)
            if (out.boats[i].seed==b.boats[i].seed) move(out.boats[i].origin,b.boats[i].origin,50.);
        for (std::size_t i=0;i<std::min(out.trains.size(),b.trains.size());++i)
            move(out.trains[i].origin,b.trains[i].origin,130.);
        for (std::size_t i=0;i<std::min({out.feet.size(),b.feet.size(),out.variants.size(),b.variants.size()});++i)
            if (out.variants[i]==b.variants[i]) move(out.feet[i],b.feet[i],120.);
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
            // A projectile no longer has a draw entry in its impact frame.
            // Carry it to the contact point before the fireball appears.
            if (d.id!=weapons::Id::Count) continue;
            for (const auto& hit:b.contacts)
                if (d.visual==weapons::airVisual(hit.weapon)) { move(d.at,hit.at,1300.); break; }
        }
        for (auto& p:out.particles) {
            p.pos+=glm::dvec3(p.vel)*elapsed;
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
        // Keep the newest live sample even between 24 Hz recording ticks.
        if (tail_) evict(frames_.size()-1);
        tail_=!empty() && t<next_ && hits.empty();
        if (t>=next_ || empty()) next_=(std::floor(t/step)+1.)*step;
        frames_.push_back(std::move(frame));
        bytes_+=frames_.back().bytes();
        while (size()>2 && frames_[1].time<=t-length) evict(0);
        // Under crowd/particle pressure thin the closest ordinary pair.
        // Retain the time window, exact impact instants and both end points.
        while (bytes_>budget && size()>2) {
            std::size_t best=1;
            double gap=1e30;
            for (std::size_t i=1;i+1<size();++i) {
                const double span=frames_[i+1].time-frames_[i-1].time+(frames_[i].contacts.empty() ? 0. : 100.);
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

} // namespace replay
