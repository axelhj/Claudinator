#include "battlefield.hpp"

#include "gen/military.hpp"
#include "play.hpp"

#include <glm/gtc/matrix_transform.hpp>

namespace battle {
namespace {
Point xz(glm::dvec3 p) { return {p.x,p.z}; }
constexpr Key kDefence=1u<<30, kWreck=1u<<31;
}

void Field::soldier(const Unit& u,Point p,float heading,bool moving,Play& play) {
    const auto k=u.identity(site_->opening.seed);
    const auto* dug=dugout(u.work);
    const bool climbing=play.climbing(dug ? dug->key : crew_.lastSite(k));
    if (auto placed=crew_.place(u,k,dug,clock_,view_.units(),climbing)) {
        paths_[k]={xz(placed->at),clock_};
        soldiers_.push_back(*placed);
        return;
    }
    const auto was=paths_.find(k);
    const auto goal=clear(formation(u,p),.6);
    const auto last=was==paths_.end() ? goal : was->second.at;
    p=route(k,goal,.52);
    if (blocked(p,p,.52) || plan_.island().reservesWater(p,.4)) return;
    if (glm::distance(p,last)>.001) {
        heading=float(std::atan2(p.x-last.x,p.y-last.y));
        moving=true;
    }
    const auto phase=float(clock_*(moving ? 6. : .63)+u.id*1.7);
    const auto crouch=!moving && (u.dug || u.hidden);
    if (crouch && u.dug) {
        const auto facing=site_->centre-p;
        heading=float(std::atan2(facing.x,facing.y)+.22*std::sin(u.id*2.3));
    }
    soldiers_.push_back({u.kind,{p.x,floor(play,p)+.018,p.y},heading,u.side,phase,moving,k,
                         crouch ? Posture::Crouching : Posture::Standing});
    if (moving || !u.dug) return;

    // Dig in only where Battle has established a position. Nearby men
    // share sections of parapet, with space to move behind the sacks.
    const auto q=p+Point(std::sin(heading),std::cos(heading))*1.18;
    if (blocked(p,q,.48) || blocked(q,q,1.3) || plan_.island().reservesWater(q,1.)) return;
    for (auto& m:hardware_) if (glm::distance(xz(m.at),q)<3.05) return;
    for (auto& s:soldiers_) if (glm::distance(xz(s.at),q)<.99) return;
    MilitaryDraw bank{MilitaryKind::Earthwork,{q.x,floor(play,q),q.y},heading,u.side};
    bank.key=k|kDefence;
    bank.up=normal(q,.85);
    hardware_.push_back(bank);
}

void Field::passengers(const Unit& u,const MilitaryDraw& truck) {
    // The transport has two facing benches. A lost passenger leaves
    // their own place empty instead of renumbering everyone behind them.
    const auto body=gen::militaryPose(truck).joints[0].transform;
    for (int id=1;id<=20;++id) {
        if (!(u.crew&seat(id))) continue;
        const float side=id%2 ? -1.f : 1.f;
        const auto local=glm::vec4(side*.78f,1.746f,-3.62f+((id-1)/2)*.55f,1);
        const auto feet=truck.at+glm::dvec3(body*local);
        const bool assault=(id+u.side*3)%4==0;
        soldiers_.push_back({assault ? Kind::Ops : Kind::Crew,feet,truck.yaw-side*1.57079633f,u.side,
                             float(id*2.39+clock_*.4),false,truck.key|Key(id),Posture::Seated,truck.up});
    }
}

// Compare complete rosters, never the distance-culled render list. This
// also retains losses when the fighting was outside the player's view.
void Field::remember(Play& play,const Turn& next) {
    if (!view_.turn()) return;
    std::erase_if(planes_,[&](const auto& jet) {
        const auto alive=[&](const Unit& u){return u.kind==Kind::Jet && u.side==sideOf(jet.key);};
        if (std::none_of(next.units().begin(),next.units().end(),alive)) {
            const auto at=jet.draw.origin+glm::dvec3(0,1.95,0);
            play.forces().lostJet(jet.key);
            play.blastWave(at);
            if (!jet.flying) {
                play.firePatches_.push_back({jet.draw.origin,play.fires_.seconds(),play.fires_.seconds()+18.});
                play.igniteNear(at,4.f);
            }
            return true;
        }
        return false;
    });
    std::array<std::array<Key,64>,3> survivors{};
    for (auto& u:next.units()) {
        auto& mask=survivors[u.side][u.group];
        if (u.id) mask|=seat(u.id);
        else mask|=u.crew;
    }
    const auto& s=*site_;
    for (auto& u:view_.units()) {
        if (!u.id && !u.crew) continue;
        const auto alive=survivors[u.side][u.group];
        const auto lost=(u.id ? seat(u.id) : u.crew)&~alive;
        if (!lost) continue;
        const Key k=u.identity(s.opening.seed);
        auto p=s.project(glm::mix(u.from,u.to,view_.fraction()),view_.bases());
        if (const auto* d=dugout(u.work)) p=crew_.map(*d,u);
        else p=u.id ? clear(formation(u,p),.6) : clear(p,radius(u.kind));
        p=tracked(k,p);
        const auto& land=plan_.island();
        if (!u.id && !alive) {
            MilitaryDraw wreck{u.kind==Kind::Tank ? MilitaryKind::Tank : MilitaryKind::Transport,
                               {p.x,land.ground(p)+.1,p.y},float(u.heading),u.side};
            for (auto& old:hardware_) if (old.key==k) wreck=old;
            wreck.wreck=true;
            wreck.key=k|kWreck;
            wrecks_.push_back(wreck);
        }
        // Crew inside a sealed tank remain with the wreck.
        if (u.kind==Kind::Tank) continue;
        for (int id=1;id<=23;++id) {
            if (!(lost&seat(id))) continue;
            Point q=p;
            if (u.crew) {
                const double a=id*2.399963;
                q=clear(p+Point(std::sin(a),std::cos(a))*(4.9+.9*(id%3)),.65);
            }
            if (land.reservesWater(q,.25)) continue;
            Person dead{u.id ? u.kind : Kind::Crew,{q.x,land.ground(q)+.025,q.y},
                        float(u.heading+id*.53),u.side,0,false,k|Key(id),Posture::Fallen,normal(q,.8)};
            if (const auto* d=dugout(u.work)) {
                auto local=d->local(dead.at);
                local.y=local.z< -1.f && d->shelter ? -4.53f : d->floor(local.x)+.02f;
                dead.at=d->world(local);
                dead.up={0,1,0};
            }
            for (auto& old:soldiers_) if (old.key==dead.key && (u.id || old.posture!=Posture::Seated)) {
                dead.at=old.at;
                dead.heading=old.heading;
            }
            if (u.id) crew_.casualty(dead);
            fallen_.push_back({dead,clock_});
        }
    }
}

void Field::acceptLosses(Play& play) {
    auto lost=play.forces().takeLosses(site_->opening.seed);
    if (lost.empty()) return;
    Turn next=view_;
    for (Key k:lost) {
        next.retire(k);
        // A worker can already own the following turn. Never touch that
        // Lua state from this thread until the completed snapshot returns.
        losses_.push_back({view_.turn()+(sim_ ? 0 : 1),k});
        if (sim_) sim_->remove(k);
        else deferred_.push_back(k);
    }
    remember(play,next);
    view_=std::move(next);
}

void Field::aftermath(glm::dvec3 eye) {
    for (auto& casualty:fallen_) {
        auto p=casualty.person;
        if (glm::distance(eye,p.at)>205.) continue;
        p.phase=float(clock_-casualty.when);
        soldiers_.push_back(p);
    }
    for (auto& wreck:wrecks_) if (glm::distance(eye,wreck.at)<1400.) hardware_.push_back(wreck);
}

}
