#include "police/patrols.hpp"
#include "police/livery.hpp"
#include "play.hpp"
#include "gen/carport.hpp"

namespace police {
namespace {
glm::dvec2 flat(glm::dvec3 p) { return {p.x,p.z}; }

bool empty(glm::dvec2 p,std::span<const traffic::Obstacle> traffic,double padding) {
    for (const auto& other:traffic)
        if (glm::distance(p,glm::dvec2(other.pos))<other.halfLength+padding) return false;
    return true;
}
}

gen::Model Patrol::model() const {
    return kind==Unit::Van ? gen::Model::Van : kind==Unit::Motorcycle ? gen::Model::CruiserBike : gen::Model::Sedan;
}

int Patrol::uniform() const {
    if (kind==Unit::Van) return People::kScram;
    if (kind==Unit::Motorcycle) return People::kMotorOfficer;
    return People::kOfficer+int(id%2);
}

void Patrols::placeCar(Patrol& u,int lane,double s,glm::dvec3 at,glm::dvec2 heading) {
    const auto spec=gen::carSpec(u.model());
    u.heading=heading;
    u.at=at;
    u.car=std::make_unique<phys::Vehicle>(p_.world_,spec,at,float(std::atan2(heading.x,heading.y)));
    u.driver=std::make_unique<traffic::Driver>(*u.lanes,lane,s,spec.wheelbase,u.id);
}

bool Patrols::garage(Patrol& u,std::span<const traffic::Obstacle> traffic) {
    // Use the nearest intact, streamed entrance. This includes offices
    // generated lazily in subdistricts far from a city's headquarters.
    glm::dvec3 mouth{};
    glm::dvec2 forward{};
    const double limit=scripted_ ? 12. : 235.;
    double best=limit,depth=0.,drop=0.;
    for (const auto& [key,cell]:p_.cells_) if (cell.loaded) {
        for (const auto& plot:cell.buildings) {
            if (!gen::policeFacility(plot.facility)) continue;
            const auto* ruin=p_.fires_.state(cell.cell,plot.seed);
            if (ruin && ruin->ruined()) continue;
            const auto origin=grid::cellOrigin(cell.cell);
            const auto f=glm::dvec2(plot.forward),right=glm::dvec2(f.y,-f.x);
            const auto entrance=origin+glm::dvec2(plot.centre)+right*double(plot.drive.start.x)
                                +f*double(plot.footprint.max.y);
            const auto d=glm::distance(entrance,flat(player_));
            if (d>=best || !empty(entrance,traffic,3.8)) continue;
            const gen::carport::Lane drive(plot);
            const auto bay=double(drive.parkingCentre());
            if (std::any_of(units_.begin(),units_.end(),[&](const auto& other) {
                return other.motor() && glm::distance(flat(other.at),entrance)<bay+6.;
            })) continue;
            if (!empty(entrance-f*bay,traffic,3.8)) continue;
            best=d;
            forward=f;
            depth=bay;
            drop=drive.underground ? gen::carport::drop : 0.;
            mouth={entrance.x,plot.base+gen::carport::sill,entrance.y};
        }
    }
    if (best>=limit) return false;
    const auto right=glm::dvec2(-forward.y,forward.x);
    const auto entry=flat(mouth);
    const double toward=u.leaveAt && glm::dot(u.goal-entry,right)<-4. ? -1. : 1.;
    for (double hand:{toward,-toward}) {
        const auto direction=right*hand;
        double s=0.;
        const auto lane=u.lanes->nearest(entry+forward*5.,direction,27.,s);
        if (lane<0) continue;
        const auto& road=u.lanes->lanes[lane];
        if (road.link || road.crossing || glm::dot(direction,road.dir(s))<.96) continue;
        const auto contact=road.point(s)-entry;
        const auto distance=glm::dot(contact,forward);
        if (std::abs(glm::dot(contact,direction))>1. || distance<6.9 || distance>28.) continue;
        u.home=mouth;
        u.depot={entry,forward,-direction,distance,depth};
        // A quiet shift change can bring the previous cruiser in from
        // the street. An emergency always sends a vehicle out.
        if (!u.leaveAt && u.id%3==0 && u.kind==Unit::Cruiser && s>27.) {
            const auto back=std::min(s-3.,65.);
            const auto q=road.point(s-back);
            const auto floor=u.lanes->height(lane,q).value_or(p_.plan_.island().ground(q));
            const auto y=p_.world_.groundBelow(q.x,q.y,float(floor+3.),float(floor-4.));
            if (p_.loaded(q) && glm::distance(q,entry+forward*distance-direction*back)<.7 &&
                glm::distance(q,flat(player_))>20. && std::abs(y-floor)<2. && empty(q,traffic,5.)) {
                u.depot.along=direction;
                u.returning=true;
                placeCar(u,lane,s-back,{q.x,y+.08,q.y},direction);
                return true;
            }
        }
        const auto start=mouth-glm::dvec3(depth*forward.x,drop-.08,depth*forward.y);
        u.atStation=true;
        placeCar(u,lane,s,start,forward);
        return true;
    }
    return false;
}

bool Patrols::land(Patrol& u,std::span<const traffic::Obstacle> traffic,bool search) {
    u.lanes=p_.traffic_.graph();
    if (!u.lanes || u.lanes->lanes.empty()) return false;
    if (u.motor() && u.slot==0 && garage(u,traffic)) return true;
    const auto* walks=p_.crowd_ ? p_.crowd_->walks() : nullptr;
    if (u.kind==Unit::Foot && !walks) u.kind=Unit::Cruiser;
    const auto& graph=u.kind==Unit::Foot ? *walks : *u.lanes;
    const auto player=flat(player_);
    const float minimum=scripted_ ? 16.f : search ? 94.f : 108.f;
    const float maximum=scripted_ ? 44.f : search ? 160.f : 200.f;
    Rng r(u.id);
    for (int attempt=0;attempt<24;++attempt) {
        const double a=r.uniform(0.f,6.283185f);
        const auto dir=glm::dvec2(std::cos(a),std::sin(a));
        const auto near=player+dir*double(r.uniform(minimum,maximum));
        double s=0.;
        const auto lane=graph.nearest(near,u.motor() && search && attempt<15 ? -dir : glm::dvec2(0),47.,s);
        if (lane<0) continue;
        const auto& path=graph.lanes[lane];
        if (path.link || path.crossing || path.length()<8.) continue;
        s=std::clamp(s,3.,path.length()-3.);
        const auto q=path.point(s);
        const auto range=glm::distance(q,player);
        if (range<minimum*.86 || range>maximum*1.1 || !p_.loaded(q) || !empty(q,traffic,u.motor()?5.:1.)) continue;
        if (std::any_of(units_.begin(),units_.end(),[&](const auto& v){return glm::distance(q,flat(v.at))<12.;})) continue;
        const auto height=graph.height(lane,q).value_or(p_.plan_.island().ground(q));
        const auto ground=p_.world_.groundBelow(q.x,q.y,float(height+3.),float(height-4.));
        if (std::abs(ground-height)>3. || ground<0.) continue;
        u.at={q.x,ground+.075,q.y};
        u.home=u.at;
        u.heading=path.dir(s);
        if (u.motor()) placeCar(u,lane,s,u.at,u.heading);
        else {
            if (!search) u.goal=path.point(std::min(path.length(),s+60.));
            walkOut(u,u.at);
            if (u.officers.empty()) continue;
        }
        return true;
    }
    return false;
}

void Patrols::drive(Patrol& u,std::span<const traffic::Obstacle> traffic,float dt) {
    const auto at=flat(u.at);
    const auto target=u.spotted ? flat(player_) : u.goal;
    const auto distance=glm::distance(target,at);
    // Keep an outlying contact alive beyond the collider window. Resume
    // on a supported road only if it catches the player again.
    if (!p_.loaded(at) || glm::distance(at,flat(player_))>420.) {
        u.car.reset();
        u.driver.reset();
        u.officers.clear();
        if (!u.spotted || u.disabled) { u.expires=now(); return; }
        if (distance>1.) {
            u.heading=(target-at)/distance;
            u.at+=glm::dvec3(u.heading.x,0,u.heading.y)*(19.*dt);
        }
        return;
    }
    if (!u.car) {
        u.lanes=p_.traffic_.graph();
        if (!u.lanes) return;
        double s=0.;
        const auto lane=u.lanes->nearest(at,u.heading,70.,s);
        if (lane<0) return;
        const auto& path=u.lanes->lanes[lane];
        const auto q=path.point(s);
        if (!p_.loaded(q) || !empty(q,traffic,5.)) return;
        const double y=u.lanes->height(lane,q).value_or(p_.plan_.island().ground(q));
        const auto floor=p_.world_.groundBelow(q.x,q.y,float(y+3.),float(y-5.));
        if (std::abs(floor-y)>3.) return;
        placeCar(u,lane,s,{q.x,floor+.075,q.y},path.dir(s));
    }
    auto& car=*u.car;
    const auto body=car.body(1.f,u.at);
    traffic::Sense s;
    s.pos=at;
    s.forward=glm::normalize(glm::vec2(body[2].x,body[2].z)+glm::vec2(0,1e-6f));
    u.heading=s.forward;
    s.speed=car.forwardSpeed();
    s.upright=body[1].y>.5f;
    s.bike=gen::isBike(u.model());
    const auto halt=phys::DriveInput{.handbrake=true,.brake=true};
    if (u.disabled || !u.officers.empty()) {
        if (u.door>0 && now()>u.nextThink && !u.boarding(player_,now())) u.door=std::max(0.f,u.door-2.f*dt);
        car.drive(halt,dt);
        return;
    }
    if (u.returning) {
        if (u.depot.parked(at)) u.atStation=true;
        car.drive(u.atStation ? halt : u.depot.guide(at,u.heading,s.speed,car.spec().wheelbase,true),dt);
        return;
    }
    if (u.atStation) {
        if (!u.depot.cleared(at)) {
            car.drive(u.depot.guide(at,u.heading,s.speed,car.spec().wheelbase,false),dt);
            return;
        }
        u.atStation=false;
    }
    const bool dismount=(u.inspecting && distance<16.) ||
        (u.spotted && distance<17. && p_.airVelocity().y<4.f &&
         (!p_.driving() || std::abs(p_.car()->forwardSpeed())<4.f));
    if (u.inspecting && distance<75.) {
        // A driver reversing and retrying a blocked turn isn't stationary.
        // Walk the last stretch if the car makes less progress than a walker.
        const double closing=s.speed*glm::dot(u.heading,target-at)/std::max(1.,distance);
        u.stopped=std::max(0.,u.stopped+dt*std::clamp(1.-closing/1.45,-4.,1.5));
    } else u.stopped=(std::abs(s.speed)<.6f && u.spotted) ? u.stopped+dt : 0.;
    const bool blocked=u.inspecting ? u.stopped>5. : u.stopped>3. && distance<65.;
    if (dismount || blocked || (s.bike && car.riderFalls())) {
        car.drive(halt,dt);
        if (std::abs(s.speed)<1.25f) {
            u.door=std::min(1.f,u.door+dt*2.7f);
            if (u.door>=.9f) {
                walkOut(u,u.at);
                u.nextThink=now()+1.2;
            }
        }
        return;
    }
    u.door=std::max(0.f,u.door-2.f*dt);
    for (const auto& other:traffic) {
        const auto delta=other.pos-s.pos;
        const float gap=glm::dot(delta,s.forward);
        if (gap<1.f || gap>30.f || !traffic::sameLevel(float(u.at.y),other.y)) continue;
        if (std::abs(delta.x*s.forward.y-delta.y*s.forward.x)>other.halfWidth+1.f) continue;
        if (gap>=s.gap) continue;
        s.gap=std::max(.1f,gap-car.spec().half.z-other.halfLength);
        s.gapSpeed=glm::dot(other.vel,s.forward);
    }
    if (u.spotted || (u.leaveAt>now() && distance>12.)) u.driver->chase(target);
    else u.driver->chase({});
    auto input=u.driver->update(s,dt);
    if (u.inspecting && s.speed>0.f && s.speed*s.speed>9.*std::max(5.,distance-10.)) {
        input.throttle=0;
        input.brake=true;
    }
    car.drive(input,dt);
}

void Patrols::afterStep(fx::Particles* effects) {
    for (auto& u:units_) if (u.car) {
        u.car->afterStep(effects);
        u.at=u.car->precisePosition();
    }
}

}
