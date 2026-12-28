#include "battlefield.hpp"

#include "gen/airfield.hpp"
#include "gen/cell.hpp"
#include "military_people.hpp"
#include "play.hpp"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>

namespace battle {
namespace {
Point right(Point p) { return {p.y,-p.x}; }
Point xz(glm::dvec3 p) { return {p.x,p.z}; }
float yaw(Point d) { return float(std::atan2(d.x,d.y)); }

AircraftDraw fighter(glm::dvec3 at,float heading,bool flying) {
    AircraftDraw draw;
    draw.craft=gen::Craft::Fighter;
    draw.origin=at;
    const auto body=glm::rotate(glm::mat4(1),heading,glm::vec3(0,1,0));
    draw.joints.fill(body);
    if (flying) {
        static const auto pivot=gen::craftSpec(gen::Craft::Fighter).gearPivot();
        for (std::size_t j=2;j<draw.joints.size();++j)
            draw.joints[j]=glm::scale(glm::translate(body,pivot),glm::vec3(0));
    }
    return draw;
}

military::Role role(Kind k) {
    using R=military::Role;
    switch (k) {
    case Kind::Ops: return R::Ops;
    case Kind::Operator: return R::Drone;
    case Kind::Pilot: return R::Pilot;
    case Kind::Crew: return R::Crew;
    default: return R::Infantry;
    }
}

MilitaryKind model(Kind k) {
    switch (k) {
    case Kind::Truck: return MilitaryKind::Transport;
    case Kind::Gun: return MilitaryKind::Artillery;
    case Kind::AA: return MilitaryKind::AntiAir;
    case Kind::Quad: return MilitaryKind::Quad;
    case Kind::Wing: return MilitaryKind::Wing;
    default: return MilitaryKind::Tank;
    }
}
}

Field::Field(const town::Plan& plan) : plan_(plan),site_(locate(plan)) {
    if (!site_) return;
    const auto home=grid::cellAt(site_->centre.x,site_->centre.y);
    for (int x=home.x-1;x<=home.x+1;++x) for (int z=home.z-1;z<=home.z+1;++z) {
        const grid::CellCoord cell{x,z};
        for (auto& b:gen::planCell(plan_,cell)) {
            const Point p=grid::cellOrigin(cell)+Point(b.centre),f(b.forward);
            const Point c(b.footprint.centre());
            walls_.push_back({p+f*c.y+right(f)*c.x,f,Point(b.footprint.size())*.5});
        }
    }
}

// Battle has no knowledge of the town's individual lots. Project a body
// overlapping a house to the closest free side without moving the blast.
Point Field::clear(Point p,double radius) const {
    for (auto& b:walls_) {
        const auto d=p-b.centre;
        if (glm::dot(d,d)>6400.) continue;
        const double x=glm::dot(d,right(b.front)),z=glm::dot(d,b.front);
        const double dx=b.size.x+radius-std::abs(x),dz=b.size.y+radius-std::abs(z);
        if (dx<=0 || dz<=0) continue;
        p+=dx<dz ? right(b.front)*std::copysign(dx,x) : b.front*std::copysign(dz,z);
    }
    return p;
}

void Field::step(Play& play,double seconds) {
    sim_->advance(seconds);
    if (sim_->events().empty()) return;
    volley_=sim_->events();
    recoil_=1;
    for (auto& shot:volley_) {
        shot.at=site_->project(shot.at,sim_->bases());
        shot.from=site_->project(shot.from,sim_->bases());
        if (shot.heavy) play.battleImpact(shot.at,shot.bomb,shot.direct);
        if (!shot.bomb && shot.at!=shot.from)
            gunfire_.emplace_back(shot.from.x,plan_.island().ground(shot.from)+1.4,shot.from.y);
    }
}

void Field::stage(Play& play,double seconds) {
    if (!site_) return;
    if (!sim_) sim_=pending_.valid() ? pending_.get() : std::make_unique<Host>();
    step(play,seconds);
}

void Field::update(Play& play,glm::dvec3 eye,float seconds) {
    gunfire_.clear();
    hardware_.clear();
    soldiers_.clear();
    planes_.clear();
    jet_.reset();
    if (!site_) return;
    if (inspection_) return showKit();
    const auto& s=*site_;
    const auto here=xz(eye);
    const double d=glm::distance(s.centre,here);
    const double apron=std::min(glm::distance(s.aprons[0],here),glm::distance(s.aprons[1],here));
    if (!sim_) {
        if (!pending_.valid()) {
            if (std::min(d,apron)>2250.) return;
            pending_=std::async(std::launch::async,[]{ return std::make_unique<Host>(); });
        }
        if (pending_.wait_for(std::chrono::seconds(0))!=std::future_status::ready) return;
        sim_=pending_.get();
    }
    if (d>glm::distance(s.aprons[0],s.aprons[1])+18000. && apron>3000.) return;
    // Do not spend the opening engagement while the player is still
    // approaching the district. Compress long marches between contacts.
    const double dt=std::clamp(seconds,0.f,.1f);
    if (dt>0. && (clock_>0. || d<550. || apron<1100.)) {
        clock_+=dt;
        recoil_=std::max(0.f,recoil_-float(dt)*3.3f);
        const double rate=sim_->turn()<510 ? 1.5 : sim_->turn()<685 ? 5. : 18.;
        step(play,dt*rate);
    }
    render(eye);
}

void Field::render(glm::dvec3 eye) {
    const auto& land=plan_.island();
    const auto& s=*site_;
    const auto here=xz(eye);
    const auto project=[&](Point p){ return s.project(p,sim_->bases()); };
    const auto axis=glm::normalize(s.aprons[1]-s.aprons[0]);
    const auto down=-right(axis);
    const double t=sim_->fraction();
    for (auto& u:sim_->units()) {
        auto p=project(glm::mix(u.from,u.to,t));
        const double range=glm::distance(here,p);
        const bool human=u.id!=0;
        if (range>(human ? 235. : u.kind==Kind::Jet ? 3200. : 1400.)) continue;
        const Point dir=axis*std::cos(u.heading)+down*std::sin(u.heading);
        const auto movement=project(u.to)-project(u.from);
        const auto heading=yaw(glm::length(movement)>.01 ? movement : dir);
        const auto& a=plan_.airfields()[s.fields[u.side-1]];
        if (u.kind==Kind::Jet) {
            const double distance=glm::distance(p,s.aprons[u.side-1]);
            const double f=glm::smoothstep(0.,720.,distance);
            const auto runway=a.along*(glm::dot(dir,a.along)<0. ? -1. : 1.);
            const auto direction=glm::mix(runway,dir,f);
            if (!u.flying) p=a.at(0.,a.apronFrom()+24.);
            const double altitude=glm::mix(a.height+.08,land.ground(p)+128.,f);
            const glm::dvec3 at(p.x,altitude,p.y);
            planes_.push_back(fighter(at,yaw(direction),f>.25));
            if (u.flying && (!jet_ || glm::distance(eye,at)<glm::distance(eye,*jet_))) jet_=at;
            continue;
        }
        if (human) {
            const double angle=u.id*2.399963;
            const double spacing=std::sqrt(double(u.id))*1.6;
            p+=Point(std::cos(angle),std::sin(angle))*spacing;
            if (u.group==3) {
                const auto billet=gen::barracksOf(a)[(u.id-1)%2];
                p=a.at(billet.x+(u.id-10)*.78,billet.y-7.-(u.id%3)*1.6);
            }
            p=clear(p,.6);
            if (land.reservesWater(p,.4)) continue;
            const bool walking=glm::length(movement)>.01;
            const auto phase=float(clock_*(walking ? 6. : .63)+u.id*1.7);
            soldiers_.push_back({u.kind,{p.x,land.ground(p)+.018,p.y},heading,u.side,phase,walking});
            continue;
        }
        if (!u.flying) {
            p=clear(p,3.);
            for (auto& other:hardware_) {
                const auto delta=p-xz(other.at);
                if (glm::length(delta)<9.) p=clear(xz(other.at)+right(dir)*10.,3.);
            }
            if (land.reservesWater(p,1.)) continue;
        }
        const double height=u.flying ? (u.kind==Kind::Quad ? 52. : 120.) : .1;
        MilitaryDraw modelDraw{model(u.kind),{p.x,land.ground(p)+height,p.y},heading,u.side};
        modelDraw.phase=float(clock_);
        if (!u.flying) {
            const auto slope=[&](Point off){ return (land.ground(p-off)-land.ground(p+off))*.25; };
            modelDraw.up=glm::normalize(glm::vec3(slope({2,0}),1,slope({0,2})));
            for (auto& shot:volley_) {
                if (shot.side!=u.side || !shot.heavy || shot.bomb || glm::distance(shot.from,p)>25.) continue;
                modelDraw.aim=yaw(shot.at-p)-heading;
                modelDraw.firing=recoil_;
            }
        }
        hardware_.push_back(modelDraw);
    }
}

// Preview the shot reserved by B.begin. Only B.complete can apply
// damage. Rifle and gun tracers share the aircraft tracer mesh.
void Field::incoming(std::vector<weapons::Draw>& out,glm::dvec3 eye) const {
    if (!sim_ || inspection_) return;
    const auto& land=plan_.island();
    for (auto& shot:sim_->incoming()) {
        const double left=sim_->untilImpact();
        const double duration=shot.bomb ? 2. : shot.heavy ? 1. : .45;
        if (left>duration) continue;
        const auto start=site_->project(shot.from,sim_->bases());
        const auto end=site_->project(shot.at,sim_->bases());
        const double t=1.-left/duration;
        const auto p=glm::mix(start,end,t);
        if (glm::distance(p,xz(eye))>1400.) continue;
        const double from=land.ground(start)+(shot.bomb ? 128. : 1.6);
        const double to=land.ground(end)+(shot.bomb ? 0. : 1.);
        const auto height=glm::mix(from,to,shot.bomb ? t*t : t);
        auto dir=glm::vec3(end.x-start.x,(to-from)*(shot.bomb ? 2.*t : 1.),end.y-start.y);
        if (glm::dot(dir,dir)<.001f) continue;
        dir=glm::normalize(dir);
        const auto up=std::abs(dir.y)<.98f ? glm::vec3(0,1,0) : glm::vec3(1,0,0);
        const auto pose=glm::inverse(glm::lookAt(glm::vec3(0),dir,up));
        const auto model=shot.bomb ? weapons::Visual::Bomb : weapons::Visual::Tracer;
        out.push_back({weapons::Id::Count,{p.x,height,p.y},pose,0.f,model});
    }
}

void Field::drawPeople(const People& people,std::vector<int>& variants,std::vector<glm::dvec3>& feet,
                       std::vector<glm::mat4>& joints) const {
    for (auto& p:soldiers_)
        military::append(people,p.at,p.heading,p.side,role(p.kind),p.phase,p.moving,variants,feet,joints);
}

void Field::drawPlanes(std::vector<AircraftDraw>& out) const {
    out.insert(out.end(),planes_.begin(),planes_.end());
}

// Inspection views use the same equipment, shaders, poses and lighting as
// the live scene. No mission order or simulation state is changed.
void Field::showKit() {
    const auto& a=plan_.airfields()[site_->fields[0]];
    const auto centre=a.at(310.,0.);
    const float facing=yaw(a.side*(glm::dot(a.side,Point(.45,.3))>0. ? 1. : -1.));
    if (inspection_==1) {
        constexpr Kind roles[]={Kind::Infantry,Kind::Ops,Kind::Operator,Kind::Pilot};
        for (int i=0;i<8;++i) {
            const auto p=centre+a.along*((i-3.5)*1.42);
            soldiers_.push_back({roles[i%4],{p.x,a.height+gen::kApronLift,p.y},facing+.22f,i/4+1,i*.58f,false});
        }
    } else {
        for (int i=0;i<6;++i) {
            const auto p=centre+a.along*(i<4 ? (i-1.5)*7.5 : (i-4.5)*11.);
            hardware_.push_back({MilitaryKind(i),{p.x,a.height+(i<4 ? gen::kApronLift : 5.),p.y},facing+.42f,1+i%2});
        }
    }
}
}
