#include "police/patrols.hpp"
#include "play.hpp"

namespace police {
namespace {
glm::dvec2 flat(glm::dvec3 p) { return {p.x,p.z}; }
}

bool Patrol::active() const {
    if (officers.empty()) return !disabled && kind!=Unit::Foot;
    return std::any_of(officers.begin(),officers.end(),[](auto& o){ return !o->doll; });
}

glm::dvec3 Patrol::observer() const {
    for (const auto& member:officers) if (!member->doll) return member->feet;
    return at;
}

Patrols::~Patrols() { clear(); }

void Patrols::retire(Patrol& u) {
    if (u.air()) {
        if (!u.aircraft.IsInvalid()) p_.world_.remove({u.aircraft});
        u.aircraft=JPH::BodyID();
        p_.duty_.hangar.deploy(u.pad,false);
    }
}

void Patrols::clear() {
    for (auto& u:units_) retire(u);
    units_.clear();
    p_.duty_.blips.clear();
    p_.duty_.dispatch={};
    nextLand_=nextAir_=beat_=investigate_=nextSmoke_=0.;
}

void Patrols::scenario(int level) {
    clear();
    scripted_=true;
    const auto at=p_.plan_.frame().toWorld(flat(p_.travelPosition()));
    const auto score=level==1 ? kSmallLimit : level==2 ? kScramLimit/2 : kScramLimit*2;
    p_.duty_.record.offence(at,0,score,0,true);
}

void Patrols::smoke(std::span<const fx::Source> fires) {
    if (clock_<nextSmoke_ || fires.empty()) return;
    nextSmoke_=clock_+5.;
    std::vector<glm::dvec2> sites;
    for (const auto& fire:fires) {
        if (fire.fire<.45f && fire.smoke<.6f) continue;
        const auto site=flat(fire.at);
        if (std::any_of(sites.begin(),sites.end(),[&](auto q){return glm::distance(q,site)<250.;})) continue;
        sites.push_back(site);
        p_.duty_.smoke.notice(p_.plan_.seed(),p_.plan_.frame().toWorld(site),clock_,
                              development(p_.plan_,site)>550.);
        if (sites.size()>=12) break;
    }
}

bool Patrols::sight(const Patrol& u,double distance) const {
    if (u.spotted || distance>kSpot) return false;
    auto observer=u.observer();
    observer.y+=u.air() ? -1. : u.officers.empty() ? 1.28 : 1.56;
    const auto chest=player_+glm::dvec3(0,1.15,0);
    if (glm::distance(observer,chest)<1.) return true;
    const auto ignore=u.air() ? u.aircraft : u.car && u.officers.empty() ? u.car->id() : JPH::BodyID();
    JPH::BodyID body;
    glm::dvec3 hit;
    const auto dir=glm::normalize(chest-observer);
    if (!p_.world_.sweepRound(observer+dir*.42,chest-dir*.4,ignore,body,hit)) return true;
    return (p_.car() && p_.car()->id()==body) || (p_.plane() && p_.plane()->id()==body);
}

void Patrols::recruit(bool search,bool smoke,std::span<const traffic::Obstacle> traffic) {
    // Bound the stopped cars and sleepers left by successive attacks, too.
    if (units_.size()>=12) return;
    const auto& d=p_.duty_;
    const int level=search ? d.record.wanted().level : 0;
    const auto region=sector(p_.plan_.frame().worldSeed,p_.plan_.frame().toWorld(flat(player_)));
    const auto nextId=[&]{ return rng::hash(region,++serial_,int(now()/60)); };
    int ground=0,air=0;
    bool van=false,vehicle=false;
    for (const auto& u:units_) if (u.active() && !u.returning) {
        if (u.air()) ++air;
        else ++ground;
        van|=u.kind==Unit::Van;
        vehicle|=u.motor() && !u.disabled;
    }
    const auto incident=p_.plan_.frame().toLocal(d.record.wanted().centre);
    const bool needCar=smoke && !search && !vehicle && ground<groundLimit(2);
    if ((needCar || ground<groundLimit(level)) && now()>=nextLand_ && (search || smoke || now()>=beat_)) {
        const auto id=nextId();
        Patrol u;
        u.id=id;
        u.slot=ground;
        const auto* walks=p_.crowd_ ? p_.crowd_->walks() : nullptr;
        const bool sidewalk=walks && !walks->lanes.empty();
        const int choice=level>=3 && !van ? 0 : ground;
        u.kind=assign(id,level,choice,sidewalk);
        if (scripted_ && !ground && level<3) u.kind=level==1 ? Unit::Cruiser : Unit::Motorcycle;
        if (smoke && !search) u.kind=Unit::Cruiser;
        const auto area=glm::distance(incident,flat(player_));
        u.goal=smoke && !search ? smokeSite_ : search && area<330. ? incident : flat(player_);
        u.leaveAt=search || smoke ? now()+80. : 0.;
        u.expires=now()+(search ? kChaseLimit : 170.);
        if (land(u,traffic,search || smoke)) {
            units_.push_back(std::move(u));
            beat_=now()+90.+double(id%121);
            nextLand_=now()+(scripted_ ? 1. : 6.);
        } else nextLand_=now()+(search || smoke ? .9 : 15.);
    }
    if (air<airLimit(level) && now()>=nextAir_) {
        Patrol u;
        u.id=nextId();
        u.kind=Unit::Helicopter;
        u.slot=air;
        u.goal=glm::distance(incident,flat(player_))<450. ? incident : flat(player_);
        u.expires=now()+kChaseLimit;
        if (launch(u)) units_.push_back(std::move(u));
        nextAir_=now()+(scripted_ ? 1. : 15.);
    }
}

void Patrols::update(glm::dvec3 player,std::span<const traffic::Obstacle> traffic,float dt) {
    if (!p_.people_ || dt<=0.f) return;
    auto& duty=p_.duty_;
    const auto& record=duty.record;
    auto& dispatch=duty.dispatch;
    clock_=record.history().clock;
    player_=player;
    duty.blips.clear();
    if (p_.health_<=0.f) {
        clear();
        scripted_=false;
        return;
    }
    const auto world=p_.plan_.frame().toWorld(flat(player));
    const bool pursuing=dispatch.tracking();
    dispatch.begin(record);
    const bool searching=dispatch.searching(record,world);
    if (!searching && !pursuing && now()>=investigate_ && now()>=nextLand_) {
        if (const auto fire=duty.smoke.next(world,now())) {
            smokeSite_=p_.plan_.frame().toLocal(fire->site);
            investigate_=now()+110.;
        }
    }
    const bool smoke=now()<investigate_;
    if (!scripted_ && !searching && !smoke && !beat_) beat_=now()+15.+double(sector(p_.plan_.seed(),world)%50);
    if (searching || pursuing || smoke || now()>=beat_)
        recruit(searching || pursuing,smoke,traffic);
    const auto incident=p_.plan_.frame().toLocal(record.wanted().centre);
    bool unassigned=smoke && !searching && !pursuing;
    for (auto& u:units_) {
        const auto distance=glm::distance(u.observer(),player);
        const bool previous=u.spotted;
        u.spotted=u.active() && !u.returning && dispatch.observe(record,world,distance,previous,
                  searching && !previous && sight(u,distance));
        u.inspecting=unassigned && u.motor() && u.active() && !u.disabled && !u.returning && !u.spotted;
        if (u.spotted) {
            duty.blips.push_back(flat(u.observer()));
            u.goal=flat(player);
            u.leaveAt=now()+20.;
        } else if (previous) {
            u.leaveAt=0.;
            u.expires=std::min(u.expires,now()+20.);
        } else if (searching && u.active() && !u.returning && now()>=u.nextThink) {
            // Redeploy an existing neighbourhood patrol to the reported
            // location. Only a confirmed sighting gives continuous updates.
            if (glm::distance(incident,flat(player))<=330.) u.goal=incident;
            u.leaveAt=now()+25.;
            u.nextThink=now()+5.;
        } else if (u.inspecting) {
            unassigned=false;
            u.goal=smokeSite_;
            u.leaveAt=investigate_;
        }
        if (u.air()) fly(u,dt);
        else if (u.motor()) drive(u,traffic,dt);
        if (!u.officers.empty() && u.active()) follow(u,traffic,dt);
        if (p_.health_<=0.f) break;
    }
    if (p_.health_<=0.f) {
        clear();
        return;
    }
    std::erase_if(units_,[&](auto& u){
        if (u.spotted) return false;
        const auto distance=glm::distance(u.at,player);
        const bool done=u.air() ? u.disabled || (u.returning && (glm::distance(u.at,u.home)<1. || distance>1500.)) :
                         distance>375. || (!u.active() && (distance>140. || now()>u.expires+30.)) ||
                         (u.expires<=now() && distance>65.);
        // Retirement frees a response slot, but the disabled vehicle is
        // still a physical wreck until the player leaves this area.
        if (done && u.disabled && u.car && distance<Cars::kFarAway) {
            u.driver.reset();
            p_.cars_.adoptWreck(std::move(u.car),u.paint(),u.burnAge(now()));
        }
        if (done) retire(u);
        return done;
    });
}

}
