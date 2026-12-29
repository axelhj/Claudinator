#include "battle_contact.hpp"
#include "play.hpp"

#include <glm/gtc/matrix_transform.hpp>

namespace battle {

// Local shots do not consume orders, ammunition or randomness in Battle.
void Contact::respond(Play& play,float dt) {
    warning_-=dt;
    rifle_-=dt;
    tank_-=dt;
    const auto feet=glm::dvec3(play.focus());
    const auto target=feet+glm::dvec3(0,1.1,0);
    const bool civilian=play.onFoot();
    struct Choice {
        double range;
        Key k=0;
        glm::dvec3 from{},to{};
    };
    Choice warn{38.},fire{145.},shell{380.};
    std::vector<glm::dvec3> bystanders;
    bool searched=false;
    for (auto& [k,b]:bodies_) {
        b.aimed=std::max(0.f,b.aimed-dt);
        b.flash=std::max(0.f,b.flash-dt*3.f);
        const bool armor=b.shape==Shape::Tank;
        const bool enemy=hostile(sideOf(k));
        if ((!armor && !b.rifle) || (armor && !enemy)) continue;
        auto& choice=armor ? shell : enemy ? fire : warn;
        const float cooldown=armor ? tank_ : enemy ? rifle_ : warning_;
        if (cooldown>.5f) continue;
        const auto from=b.centre+glm::dvec3(0,armor ? .97 : .42,0);
        const auto consider=[&](glm::dvec3 to,bool walker=false) {
            const double range=glm::distance(to,from);
            if (range>choice.range || (range==choice.range && k>=choice.k)) return;
            if (range<(armor ? 13. : enemy ? .6 : 6.)) return;
            // Do not aim through buildings, other soldiers or civilian traffic.
            JPH::BodyID body;
            glm::dvec3 stop;
            if (world_.sweepRound(from,to,b.id,body,stop)) {
                const bool person=walker && (world_.userData(body)&phys::tag::kKind)==phys::tag::kPerson &&
                    glm::distance(stop,to)<.65;
                const bool vehicle=enemy && ((play.cars_.driven() && body==play.cars_.driven()->id()) ||
                    (play.flying() && body==play.plane()->id()));
                if (!person && !vehicle) return;
            }
            if (!enemy) {
                auto toward=from-to;
                toward.y=0;
                if (glm::length(toward)<4.) return;
                toward=glm::normalize(toward);
                // Aim short and to one side. Use harmless dust and sound
                // only when the entire path to the ground is unobstructed.
                to+=toward*2.7+glm::dvec3(toward.z,0,-toward.x)*1.25;
                const double y=world_.groundBelow(to.x,to.z,to.y+.45,to.y-3.5);
                if (y<=to.y-3.49 || y>to.y-.25) return;
                to.y=y+.04;
                if (world_.sweepRound(from,to,b.id,body,stop)) return;
            }
            choice={range,k,from,to};
        };
        if (civilian || enemy) consider(target);
        if (!enemy && play.crowd_ && glm::distance(from,feet)<155.) {
            if (!searched) {
                searched=true;
                for (int i=0;i<play.crowd_->count();++i) {
                    const auto& walker=play.crowd_->walker(i);
                    if (walker.down()) continue;
                    const auto p=walker.pos();
                    const auto y=world_.groundBelow(p.x,p.y,feet.y+8.,feet.y-8.);
                    bystanders.push_back({p.x,y+1.1,p.y});
                }
            }
            for (auto at:bystanders) consider(at,true);
        }
    }
    const auto shoot=[&](Choice c,float& wait,float period,bool tank,bool warning) {
        if (!c.k) return;
        auto& b=bodies_.at(c.k);
        auto dir=glm::normalize(c.to-c.from);
        b.yaw=float(std::atan2(dir.x,dir.z));
        b.pitch=float(std::asin(dir.y));
        if (b.aimed<=0) wait=std::max(wait,tank ? .5f : .28f);
        b.aimed=.95f;
        if (wait>0) return;
        wait=period;
        b.flash=1;
        if (tank) {
            play.reportBlast(c.from,false);
            c.from+=dir*5.2;
        } else {
            if (play.hostileShots_.size()<32)
                play.hostileShots_.push_back({weapons::Id::Machine,glm::vec3(c.from),glm::vec3(dir)});
            if (warning) play.particles_.impact(c.to,glm::vec3(dir),fx::Kind::Chip);
            else {
                const auto spec=weapons::spec(weapons::Id::Machine);
                JPH::BodyID id;
                glm::dvec3 hit;
                auto material=fx::Kind::Blood;
                if (world_.sweepRound(c.from,c.to,b.id,id,hit)) {
                    material=play.hitMaterial(id,hit);
                    const auto kind=world_.userData(id)&phys::tag::kKind;
                    if (kind==phys::tag::kCar) play.bulletHit(id,glm::vec3(hit),glm::vec3(dir),spec);
                    if (kind==phys::tag::kAircraft) play.planes_.hit(id,spec.joules);
                    c.to=hit;
                } else play.hurtPlayer(.155f);
                play.particles_.impact(c.to,glm::vec3(dir),material);
            }
        }
        rounds_.push_back({c.from,c.to,0,tank ? c.range/165. : .095,tank,b.id,c.k});
    };
    shoot(warn,warning_,7.f,false,true);
    shoot(fire,rifle_,.75f,false,false);
    shoot(shell,tank_,5.5f,true,false);
}

void Contact::advance(Play& play,float dt) {
    std::erase_if(rounds_,[&](Round& r) {
        const auto a=glm::mix(r.from,r.to,r.age/r.duration);
        r.age=std::min(r.duration,r.age+dt);
        if (!r.shell) return r.age>=r.duration;
        auto at=glm::mix(r.from,r.to,r.age/r.duration);
        JPH::BodyID body;
        glm::dvec3 hit;
        if (world_.sweepRound(a,at,r.source,body,hit)) at=hit;
        else if (r.age<r.duration) return false;
        play.igniteNear(at,4.f,true);
        play.blastWave(at,Play::Explosion::Heavy);
        if (glm::distance(at,glm::dvec3(play.focus()))<7.) {
            if (auto* car=play.cars_.driven()) car->bulletHit(40000);
            if (play.flying()) play.planes_.hit(play.plane()->id(),40000);
        }
        return true;
    });
}

void Contact::tracers(std::vector<weapons::Draw>& out) const {
    for (auto& r:rounds_) {
        const auto dir=glm::normalize(glm::vec3(r.to-r.from));
        const auto up=std::abs(dir.y)<.99f ? glm::vec3(0,1,0) : glm::vec3(1,0,0);
        auto pose=glm::inverse(glm::lookAt(glm::vec3(0),dir,up));
        if (r.shell) pose=glm::scale(pose,glm::vec3(2.6f));
        out.push_back({weapons::Id::Count,glm::mix(r.from,r.to,r.age/r.duration),pose,0,
                       weapons::Visual::Tracer});
    }
}
}
