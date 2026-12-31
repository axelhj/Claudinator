#pragma once

#include "police/checkpoint.hpp"
#include "rng.hpp"

#include <optional>

namespace police {

enum class Unit { Foot, Cruiser, Motorcycle, Van, Helicopter };

inline std::uint64_t sector(std::uint64_t seed,glm::dvec2 world) {
    return rng::hash(seed,0xC055,int(std::floor(world.x/10000.)),int(std::floor(world.y/10000.)));
}

inline int groundLimit(int level) { return level>=2 ? 3 : 1; }
inline int airLimit(int level) { return std::clamp(level-1,0,2); }

inline Unit assign(std::uint64_t seed,int level,int slot,bool sidewalks) {
    if (level>=3 && slot==0) return Unit::Van;
    const auto pick=rng::hash(seed,slot,level)%10;
    if (sidewalks && level<2 && pick<3) return Unit::Foot;
    return pick>=7 ? Unit::Motorcycle : Unit::Cruiser;
}

// Every unit needs its own sighting. A shared deadline prevents an endless
// relay in which reinforcements keep restarting the ten minute pursuit.
class Dispatch {
    double began_=-1.,closed_=-1.;
    bool tracking_=false;
public:
    bool searching(const Record& r,glm::dvec2 world) const {
        return r.wanted().contains(world) && r.history().active.back().filed>closed_;
    }
    void begin(const Record& r) {
        tracking_=false;
        const double now=r.history().clock;
        if (!r.wanted().level) closed_=began_=-1.;
        else if (began_>=0. && now-began_>=kChaseLimit) {
            closed_=began_+kChaseLimit;
            began_=-1.;
        }
    }
    bool observe(const Record& r,glm::dvec2 world,double range,bool engaged,bool clear) {
        const bool chase=engaged && began_>=0. && range<=kLose;
        if (!chase && !(range<=kSpot && clear && searching(r,world))) return false;
        if (began_<0.) began_=r.history().clock;
        tracking_=true;
        return true;
    }
    bool tracking() const { return tracking_; }
    double closed() const { return closed_; }
    double began() const { return began_; }
    void restore(double closed,double began=-1.) {
        tracking_=false;
        closed_=closed;
        began_=began;
    }
};

// Group the many smoke particles of one fire by neighbourhood. A call
// survives the last puff and the patrol can still reach a burnt-out site.
class SmokeWatch {
    std::vector<Incident> calls_;
public:
    const auto& pending() const { return calls_; }
    void restore(std::vector<Incident> calls) { calls_=std::move(calls); }
    void notice(std::uint64_t seed,glm::dvec2 world,double now,bool sparse) {
        for (auto& i:calls_) {
            if (glm::distance(i.call.site,world)>=250.) continue;
            i.last=now;
            return;
        }
        if (calls_.size()>=96) return;
        const auto key=rng::hash(seed,int(std::floor(world.x/250.)),int(std::floor(world.y/250.)),int(now/300.));
        const double delay=150.+double((key>>8)%91);
        calls_.push_back({{world,now+delay},now,sparse && key%5!=0});
    }
    std::optional<Call> next(glm::dvec2 here,double now) {
        std::erase_if(calls_,[&](const auto& i) { return now>std::max(i.last,i.call.due)+180.; });
        Incident* best=nullptr;
        double range=400.;
        for (auto& i:calls_) {
            const double d=glm::distance(i.call.site,here);
            if (i.dispatched || i.call.due>now || d>range || now-i.call.due>180.) continue;
            best=&i;
            range=d;
        }
        if (!best) return {};
        best->dispatched=true;
        return best->call;
    }
};

}
