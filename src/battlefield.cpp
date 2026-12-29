#include "battlefield.hpp"

#include "gen/airfield.hpp"
#include "gen/cell.hpp"
#include "military_people.hpp"
#include "play.hpp"
#include "workers.hpp"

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

Field::Field(const town::Plan& plan) : Field(plan,locate(plan),nullptr,0.) {}
Field::Field(const town::Plan& plan,std::optional<Site> site,Workers* worker,double delay)
    : plan_(plan),site_(site),worker_(worker),delay_(delay) {}

std::vector<Field::Wall> Field::streets(const town::Plan& plan,const Site& site) {
    std::vector<Wall> walls;
    const auto home=grid::cellAt(site.centre.x,site.centre.y);
    for (int x=home.x-1;x<=home.x+1;++x) for (int z=home.z-1;z<=home.z+1;++z) {
        const grid::CellCoord cell{x,z};
        for (auto& b:gen::planCell(plan,cell)) {
            const Point p=grid::cellOrigin(cell)+Point(b.centre),f(b.forward);
            const Point c(b.footprint.centre());
            walls.push_back({p+f*c.y+right(f)*c.x,f,Point(b.footprint.size())*.5,cell,b.seed});
        }
    }
    return walls;
}

// A single worker owns each Lua state until it returns a complete turn.
// The main thread interpolates its copy and never waits on the worker.
struct Field::Completed {
    std::unique_ptr<Host> sim;
    std::vector<Wall> walls;
    std::vector<Play::PreparedBlast> hits;
};

void Field::submit() {
    auto task=std::make_shared<std::packaged_task<std::shared_ptr<Completed>()>>(
        [sim=std::move(sim_),site=*site_,&plan=plan_,turn=resumeTurn_,
         losses=resumeTurn_ ? losses_ : std::vector<Loss>{}]() mutable {
            auto result=std::make_shared<Completed>();
            if (!sim) {
                // Skip completed turns in Lua. Only external casualties
                // require us to pause at a specific earlier turn.
                const int start=losses.empty() ? turn : std::min(turn,losses.front().turn);
                sim=std::make_unique<Host>(site.opening.seed,std::max(start-1,site.opening.warmup));
                for (const auto& loss:losses) {
                    if (loss.turn>turn) break;
                    while (sim->turn()<loss.turn && !sim->ended()) sim->advance(sim->untilImpact());
                    sim->remove(loss.key);
                }
                while (sim->turn()<turn && !sim->ended()) sim->advance(sim->untilImpact());
                result->walls=streets(plan,site);
            } else {
                sim->advance(sim->untilImpact());
                for (auto& shot:sim->events()) if (shot.heavy)
                    result->hits.push_back(Play::prepareBlast(plan,site.project(shot.at,sim->bases())));
            }
            result->sim=std::move(sim);
            return result;
        });
    pending_=task->get_future();
    worker_->submit(grid::key(grid::cellAt(site_->centre.x,site_->centre.y)),site_->centre,[task]{ (*task)(); });
}

void Field::settle(Play& play,const Completed* work) {
    for (Key k:deferred_) sim_->remove(k);
    deferred_.clear();
    remember(play,*sim_);
    view_=*sim_;
    if (view_.events().empty()) return;
    volley_=view_.events();
    recoil_=1;
    std::size_t hit=0;
    for (auto& shot:volley_) {
        shot.at=site_->project(shot.at,view_.bases());
        shot.from=site_->project(shot.from,view_.bases());
        if (shot.heavy)
            play.battleImpact(shot.at,shot.bomb,shot.direct,true,work ? &work->hits[hit++] : nullptr);
        if (!shot.bomb && shot.at!=shot.from)
            gunfire_.emplace_back(shot.from.x,plan_.island().ground(shot.from)+1.4,shot.from.y);
    }
}

// Deterministic inspection views and tests run without a background clock.
void Field::stage(Play& play,double seconds) {
    if (!site_ || pending_.valid()) return;
    delay_=0.;
    if (!sim_) {
        sim_=std::make_unique<Host>(site_->opening.seed,site_->opening.warmup);
        walls_=streets(plan_,*site_);
        view_=*sim_;
    }
    // A long inspection jump still records each loss at its own turn.
    do {
        const double step=sim_->ended() ? seconds : std::min(seconds,sim_->untilImpact());
        if (worker_) clock_+=step;
        sim_->advance(step);
        settle(play,nullptr);
        seconds-=step;
    } while (seconds>1.e-8);
}

// Even a paused map can retrieve the first snapshot. Only advance()
// resolves live turns or emits their effects.
bool Field::initialize() {
    if (view_.turn()) return true;
    if (!worker_) return false;
    if (!pending_.valid()) submit();
    if (pending_.wait_for(std::chrono::seconds(0))!=std::future_status::ready) return false;
    auto work=pending_.get();
    walls_=std::move(work->walls);
    sim_=std::move(work->sim);
    view_=*sim_;
    if (resumeTurn_) {
        view_.interpolate(view_.untilImpact()*resumeFraction_);
        for (auto k:deferred_) view_.retire(k);
        resumeTurn_=0;
    }
    return true;
}

void Field::advance(Play& play,double seconds) {
    if (!worker_) return stage(play,seconds);
    if (!initialize()) return;
    if (!pending_.valid()) submit();
    remaining_+=seconds;
    const auto elapsed=std::min(remaining_,view_.untilImpact());
    view_.interpolate(elapsed);
    remaining_-=elapsed;
    if (view_.untilImpact()>0. || pending_.wait_for(std::chrono::seconds(0))!=std::future_status::ready) return;
    auto work=pending_.get();
    sim_=std::move(work->sim);
    settle(play,work.get());
    if (!view_.ended()) submit();
}

void Field::update(Play& play,glm::dvec3 eye,float seconds) {
    gunfire_.clear();
    jet_.reset();
    if (!site_) return;
    acceptLosses(play);
    hardware_.clear();
    soldiers_.clear();
    if (inspection_) { planes_.clear(); return showKit(); }
    const auto& s=*site_;
    const auto here=xz(eye);
    const double d=glm::distance(s.centre,here);
    const double apron=std::min(glm::distance(s.aprons[0],here),glm::distance(s.aprons[1],here));
    if (d>42000. && apron>3200.) { planes_.clear(); return; }
    const double dt=std::clamp(seconds,0.f,.1f);
    if (dt>0.) {
        delay_=d<1300. ? 0. : std::max(0.,delay_-dt);
        if (delay_>0.) return;
        clock_+=dt;
        recoil_=std::max(0.f,recoil_-float(dt)*3.3f);
        const int contact=view_.turn()-s.opening.contact;
        const double rate=contact<=0 ? 1.5 : contact<176 ? 5. : 18.;
        if (!view_.ended()) advance(play,dt*rate);
    }
    planes_.clear();
    if (view_.turn()) render(play,eye);
}

Point Field::formation(const Unit& u,Point p) const {
    if (u.group==3) {
        const auto& a=plan_.airfields()[site_->fields[u.side-1]];
        const auto billet=gen::barracksOf(a)[(u.id-1)%2];
        p=a.at(billet.x+(u.id-10)*.78,billet.y-7.-(u.id%3)*1.6);
    } else {
        const double angle=u.id*2.399963;
        p+=Point(std::cos(angle),std::sin(angle))*std::sqrt(double(u.id))*1.6;
    }
    return p;
}

bool Field::mapUnits(Point player,std::vector<MapUnit>& out) {
    if (!site_) return true;
    if (!initialize()) return false;
    // Most formations are outside the streamed blocks. Bound the same
    // expanded footprints that clear() tests, including the widest truck.
    Point lo(1.e20),hi(-1.e20);
    for (const auto& b:walls_) if (!b.ruined) {
        const auto size=b.size+radius(Kind::Truck);
        const auto half=glm::abs(right(b.front))*size.x+glm::abs(b.front)*size.y;
        lo=glm::min(lo,b.centre-half);
        hi=glm::max(hi,b.centre+half);
    }
    for (const auto& u:view_.units()) {
        auto p=site_->project(glm::mix(u.from,u.to,view_.fraction()),view_.bases());
        if (const auto* d=dugout(u.work)) p=crew_.map(*d,u);
        else if (u.kind==Kind::Jet && !u.flying) p=site_->aprons[u.side-1];
        else if (!u.flying) {
            if (u.id) p=formation(u,p);
            if (p.x>=lo.x && p.x<=hi.x && p.y>=lo.y && p.y<=hi.y)
                p=clear(p,u.id ? .6 : radius(u.kind));
        }
        if (u.id || (!u.flying && u.kind!=Kind::Jet)) p=tracked(u.identity(site_->opening.seed),p);
        const MapUnit unit{p,u.kind,u.side};
        if (unit.inRange(player)) out.push_back(unit);
    }
    return true;
}

void Field::render(Play& play,glm::dvec3 eye) {
    const auto& land=plan_.island();
    const auto& s=*site_;
    const auto here=xz(eye);
    const auto project=[&](Point p){ return s.project(p,view_.bases()); };
    const auto axis=glm::normalize(s.aprons[1]-s.aprons[0]);
    const auto down=-right(axis);
    works(play,here);
    const double t=view_.fraction();
    bool refreshed=false;
    for (auto& u:view_.units()) {
        auto p=project(glm::mix(u.from,u.to,t));
        const bool human=u.id!=0;
        const auto* trench=dugout(u.work);
        const auto focus=trench ? xz(trench->centre) : human ? tracked(u.identity(s.opening.seed),p) : p;
        const double range=glm::distance(here,focus);
        if (range>(human ? 235. : u.kind==Kind::Jet ? 3200. : 1400.)) continue;
        const Point dir=axis*std::cos(u.heading)+down*std::sin(u.heading);
        const auto movement=project(u.to)-project(u.from);
        const auto heading=yaw(glm::length(movement)>.01 ? movement : dir);
        const auto& a=plan_.airfields()[s.fields[u.side-1]];
        if (!s.staff[u.side-1] && ((u.kind==Kind::Jet && !u.flying) ||
            (human && u.group==3) || (!u.flying && glm::distance(p,s.aprons[u.side-1])<120.))) continue;
        if (u.kind==Kind::Jet) {
            const double distance=glm::distance(p,s.aprons[u.side-1]);
            const double f=glm::smoothstep(0.,720.,distance);
            const auto runway=a.along*(glm::dot(dir,a.along)<0. ? -1. : 1.);
            const auto direction=glm::mix(runway,dir,f);
            if (!u.flying) p=a.at(0.,a.apronFrom()+24.);
            const double altitude=glm::mix(a.height+.08,land.ground(p)+128.,f);
            const glm::dvec3 at(p.x,altitude,p.y);
            planes_.push_back({u.identity(s.opening.seed),fighter(at,yaw(direction),f>.25),yaw(direction),u.flying});
            if (u.flying && (!jet_ || glm::distance(eye,at)<glm::distance(eye,*jet_))) jet_=at;
            continue;
        }
        if (!refreshed && !u.flying) { refreshGround(play,here); refreshed=true; }
        if (human) {
            soldier(u,p,heading,glm::length(movement)>.01,play);
            continue;
        }
        const Key k=u.identity(s.opening.seed);
        if (!u.flying) {
            const double r=radius(u.kind);
            p=clear(p,r);
            for (const auto& other:hardware_) {
                if (other.kind==MilitaryKind::Earthwork) continue;
                if (glm::distance(p,xz(other.at))<9.) p=clear(xz(other.at)+right(dir)*10.,r);
            }
            p=route(k,p,r);
            if (land.reservesWater(p,1.) || blocked(p,p,r)) continue;
        }
        const double height=u.flying ? land.ground(p)+(u.kind==Kind::Quad ? 52. : 120.) : floor(play,p)+.08;
        MilitaryDraw modelDraw{model(u.kind),{p.x,height,p.y},heading,u.side};
        modelDraw.key=k;
        modelDraw.phase=float(clock_);
        if (!u.flying) {
            modelDraw.up=normal(p,2.);
            if (u.kind==Kind::Truck && glm::distance(here,p)<207.) passengers(u,modelDraw);
            for (auto& shot:volley_) {
                if (shot.side!=u.side || !shot.heavy || shot.bomb || glm::distance(shot.from,p)>25.) continue;
                modelDraw.aim=yaw(shot.at-p)-heading;
                modelDraw.firing=recoil_;
            }
        }
        hardware_.push_back(modelDraw);
    }
    aftermath(eye);
}

// Preview the shot reserved by B.begin. Only B.complete can apply
// damage. Rifle and gun tracers share the aircraft tracer mesh.
void Field::incoming(std::vector<weapons::Draw>& out,glm::dvec3 eye) const {
    if (!view_.turn() || inspection_) return;
    const auto& land=plan_.island();
    for (auto& shot:view_.incoming()) {
        const double left=view_.untilImpact();
        const double duration=shot.bomb ? 2. : shot.heavy ? 1. : .45;
        if (left>duration) continue;
        const auto start=site_->project(shot.from,view_.bases());
        const auto end=site_->project(shot.at,view_.bases());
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
        military::append(people,p.at,p.heading,p.side,role(p.kind),p.phase,p.moving,variants,feet,joints,p.posture,p.up,p.aim);
}

void Field::drawPlanes(std::vector<AircraftDraw>& out) const {
    for (const auto& jet:planes_) out.push_back(jet.draw);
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
