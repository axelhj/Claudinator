#include "traffic/traffic.hpp"

#include "gen/parking.hpp"
#include "rng.hpp"
#include "spawn_view.hpp"
#include "traffic/lane_sampling.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace traffic {

namespace {

Obstacle obstacleOf(const phys::Vehicle& v) {
    const glm::mat4 b = v.body(1.0f);
    const glm::vec3 vel = v.velocity();
    return {{b[3].x, b[3].z}, glm::normalize(glm::vec2(b[2].x, b[2].z) + glm::vec2(0.0f, 1e-6f)),
            {vel.x, vel.z}, v.spec().half.z, v.spec().half.x, b[3].y};
}

                                                                             
bool inside(const Obstacle& o, glm::vec2 p, float margin) {
    const glm::vec2 d = p - o.pos, right(-o.forward.y, o.forward.x);
    return std::abs(glm::dot(d, o.forward)) < o.halfLength + 0.5f &&
           std::abs(glm::dot(d, right)) < o.halfWidth + margin;
}

}              

Traffic::~Traffic() { cars_.clear(); }

Sense Traffic::sense(Car& c, const std::vector<Obstacle>& all, int self) {
    const phys::Vehicle& v = *c.vehicle;
    const glm::mat4 b = v.body(1.0f);
    Sense s;
    s.pos = {b[3].x, b[3].z};
    s.forward = glm::normalize(glm::vec2(b[2].x, b[2].z) + glm::vec2(0.0f, 1e-6f));
    s.speed = v.forwardSpeed();
    s.upright = b[1].y > 0.5f;
    s.bike = gen::isBike(c.model);
                                                                         
    Driver& d = c.driver;
    const float front = v.spec().half.z;
    // Build the exact sampled corridor once. Most parked cars and walkers
    // are outside it, even when the path bends through an intersection.
    std::array<glm::vec2,27> probe;
    int count=0;
    glm::vec2 lo=s.pos, hi=s.pos;
    for(float a=front+.5f;a<40.f;a+=1.5f) {
        const glm::vec2 p(d.ahead(a));
        probe[count++]=p;
        lo=glm::min(lo,p);
        hi=glm::max(hi,p);
    }
    int first=count;
    for(int i=0;i<int(all.size()) && first;++i) {
        const auto& o=all[i];
        if(i==self || !sameLevel(o.y,b[3].y)) continue;
        const float reach=o.halfLength+o.halfWidth+1.5f;
        if(o.pos.x<lo.x-reach || o.pos.x>hi.x+reach || o.pos.y<lo.y-reach || o.pos.y>hi.y+reach) continue;
        // A bike can pass a parked car at the kerb. Keep full clearance
        // around people and moving traffic, especially crossing vehicles.
        const float side = s.bike && o.halfLength>1.5f && glm::dot(o.vel,o.vel)<.04f &&
            std::abs(glm::dot(o.forward,s.forward))>.96f ? std::min(.9f,v.spec().half.x+.25f) : .9f;
        for(int j=0;j<first;++j) if(inside(o,probe[j],side)) {
            first=j;
            s.gap=j*1.5f;
            s.gapSpeed=glm::dot(o.vel,s.forward);
            break;
        }
    }
    return s;
}

void Traffic::update(glm::vec3 player, const std::function<bool(glm::dvec2)>& loaded,
                     const std::vector<Obstacle>& others, float dt, bool deferSpawn) {
    if (!lanes_) return;
    const glm::vec2 me(player.x, player.z);
                                                                  
    std::erase_if(cars_, [&](Car& c) {
        const glm::vec3 p = c.vehicle->position();
        const float dist = glm::distance(glm::vec2(p.x, p.z), me);
        const bool wrecked = c.wrecked > 8.0f && dist > 40.0f;
        const bool gone = dist > kDespawn || !loaded({p.x, p.z}) || p.y < -50.0f || wrecked;
        if (gone)
            for (auto it = held_.begin(); it != held_.end();)
                it = it->second == c.id ? held_.erase(it) : std::next(it);
        return gone;
    });

    std::vector<Obstacle> all;
    for (const Car& c : cars_) all.push_back(obstacleOf(*c.vehicle));
    for (const Car& c : cars_) if (auto* trailer=c.vehicle->trailer()) all.push_back(obstacleOf(*trailer));
    all.insert(all.end(), others.begin(), others.end());

                                                              
    bool near = false, any = false;
    for (Car& c : cars_) {
        if (!c.chaser) continue;
        any = true;
        c.driver.chase(chase_ ? std::optional<glm::dvec2>(glm::dvec2(me)) : std::nullopt);
        const glm::vec3 p = c.vehicle->position();
        near = near || glm::distance(glm::vec2(p.x, p.z), me) < kCaughtReach;
        if (!chase_) c.chaser = false;
    }
    for (Car& c : cars_) {
        if (c.hostileDriver < 0) continue;
        const glm::vec3 at = c.vehicle->position();
        if (!hostileChase_ || glm::distance(glm::vec2(at.x, at.z), me) > 140.0f) c.hostileDriver = -1;
        c.driver.chase(c.hostileDriver >= 0 ? std::optional<glm::dvec2>(glm::dvec2(me)) : std::nullopt);
    }
    caught_ = chase_ && near ? caught_ + dt : std::max(caught_ - dt, 0.0f);
    lost_ = any ? 0.0f : lost_ + dt;
    if (!deferSpawn && chase_ && !any && lost_ > kChaserRespawn) spawn(player, loaded, all, true);

    for (std::size_t i = 0; i < cars_.size(); ++i) {
        Car& c = cars_[i];
        if(!c.chaser && c.hostileDriver<0 && c.burning<=0.f) c.driver.considerPass(all,int(i),dt);
        Sense s = sense(c, all, int(i));
                                                                           
        const int node = c.driver.nextJunction();
        const auto& graph = *c.graph;
        const bool onLink = graph.lanes[std::size_t(c.driver.lane())].link;
        std::optional<town::JunctionKey> junction;
        if (node >= 0) junction.emplace(graph.nodes[std::size_t(node)].pos);
        for (auto it = held_.begin(); it != held_.end();)
            it = it->second == c.id && it->first != junction ? held_.erase(it) : std::next(it);
        if (node >= 0 && (onLink || c.driver.toLaneEnd() < 15.0)) {
            const auto it = held_.find(*junction);
            if (it == held_.end() || it->second == c.id || c.waiting > kJunctionPatience) {
                held_[*junction] = c.id;
                c.waiting = 0.0f;
            } else {
                s.junctionHeld = true;
                c.waiting += dt;
            }
        }
        if (c.chaser || c.hostileDriver >= 0) s.gap = 1e9f;                           
        if (c.burning > 0.0f) {
            c.burning += dt;
            c.input = {.handbrake = true, .brake = true};
            c.wrecked += dt;
        } else {
            c.input = c.driver.update(s, dt);
            c.wrecked = c.driver.state() == DriverState::Crashed ? c.wrecked + dt : 0.0f;
        }
    }
    if (!deferSpawn) spawn(player, loaded, all, false);
}

void Traffic::populate(glm::vec3 player, const std::function<bool(glm::dvec2)>& loaded,
                       std::vector<Obstacle> all, const SpawnView& view, int budget, bool driving, bool flying) {
    if (!lanes_) return;
    if (thinning_) thin(player,view);
    // Let higher settings fill behind the player over several frames,
    // keeping the existing initial arrival budget and sight-line checks.
    const int goal=target(grid::cellAt(player.x,player.z));
    if (count()>=goal && !(chase_ && lost_>kChaserRespawn)) return;
    if (budget>0 && density_>100) budget=std::max(budget,1+(density_-1)/150);
    obstacles(all);
    if (chase_ && lost_ > kChaserRespawn) {
        const std::size_t before = cars_.size();
        spawn(player, loaded, all, true, &view, driving);
        if (cars_.size() > before) all.push_back(obstacleOf(*cars_.back().vehicle));
    }
    for (int i = 0; i < budget && count()<goal; ++i) {
        const std::size_t before = cars_.size();
        spawn(player, loaded, all, false, &view, driving, flying);
        if (cars_.size() > before) all.push_back(obstacleOf(*cars_.back().vehicle));
    }
}

void Traffic::setChase(bool on) {
    if (on && !chase_) lost_ = 1e9f;                                   
    chase_ = on;
    if (!on) caught_ = 0.0f;
}

std::optional<glm::vec2> Traffic::chaser() const {
    for (const Car& c : cars_)
        if (c.chaser) {
            const glm::vec3 p = c.vehicle->position();
            return glm::vec2(p.x, p.z);
        }
    return std::nullopt;
}

void Traffic::spawn(glm::vec3 player, const std::function<bool(glm::dvec2)>& loaded,
                    const std::vector<Obstacle>& all, bool chaser, const SpawnView* view, bool driving, bool flying) {
    const grid::CellCoord centre = grid::cellAt(player.x, player.z);
    if (!chaser && count()>=target(centre)) return;
    Rng r(rng::hash(seed_, 0x7AFF1C, std::int64_t(spawned_++)));
    for (int tries = 0; tries < 6; ++tries) {
        const grid::CellCoord cell{centre.x + r.range(-1, 1), centre.z + r.range(-1, 1)};
        const auto it = lanes_->byCell.find((std::uint64_t(std::uint32_t(cell.x)) << 32) | std::uint32_t(cell.z));
        if (it == lanes_->byCell.end() || it->second.empty()) continue;
        const int lane = it->second[r.below(std::uint32_t(it->second.size()))];
        const Lane& l = lanes_->lanes[std::size_t(lane)];
        if (l.length() < 12.0) continue;
        const auto origin = grid::cellOrigin(cell);
        const auto arc = localLaneArc(l, origin, origin + grid::kCellSize, r.uniform());
        if (!arc) continue;
        const double s = *arc;
        const glm::dvec2 p = l.point(s);
        const float dist = glm::distance(glm::vec2(p), glm::vec2(player.x, player.z));
        const float minimum = view && view->unrestricted() ? 18.0f : kSpawnNear;
        if (dist < minimum || dist > (flying ? kDespawn - 12.0f : kSpawnFar) || !loaded(p)) continue;
        bool clear = true;
        const float spacing=std::max(10.f,15.f-.01f*float(std::max(0,density_-100)));
        for (const auto& o:all) {
            const float gap=std::max(spacing,o.halfLength+6.f);
            const auto v=o.pos-glm::vec2(p);
            if (glm::dot(v,v)<=gap*gap) { clear=false; break; }
        }
        if (!clear) continue;
        const auto h = lanes_->height(lane, p);                                      
        const float y = h ? world_.groundBelow(float(p.x), float(p.y), float(*h) + 3.0f, float(*h) - 5.0f)
                          : world_.groundBelow(float(p.x), float(p.y), player.y + 200.0f, player.y - 200.0f);
        const glm::vec3 position(float(p.x), y, float(p.y));
        if (view && !view->unrestricted() && (!flying || glm::distance(view->eye(), position) < 170.0f) &&
            !view->hidden(position, 5.0f)) {


            if (!driving && !flying) continue;
            if (dist < 170.0f) {
                const auto eye = view->eye();
                const glm::vec3 horizontal(float(p.x)-eye.x, 0, float(p.y)-eye.z);
                const float span = glm::length(horizontal);
                const glm::vec3 across = span > .001f ? glm::vec3(-horizontal.z,0,horizontal.x)/span : glm::vec3(1,0,0);
                bool concealed = true;
                for (const float height : {0.5f, 2.5f, 4.0f})
                  for (const float side : {-4.0f, 0.0f, 4.0f}) {
                    const glm::vec3 target = glm::vec3(float(p.x), y + height, float(p.y)) + across * side;
                    const auto delta = target - eye;
                    const float length = glm::length(delta);
                    JPH::BodyID body;
                    glm::vec3 hit;
                    concealed = concealed && length > 1.0f &&
                        world_.castRay(eye, delta / length, length - 1.0f, body, hit) &&
                        world_.bodies().GetObjectLayer(body) == phys::layers::kStatic;
                }
                if (!concealed) continue;
            }
        }
        const glm::dvec2 d = l.dir(s);
        const bool coast = lanes_->plan && gen::coastalTraffic(lanes_->plan->island().shore(p));
        gen::Model model = chaser ? gen::Model::Sedan : gen::pickTrafficModel(r, coast);
        glm::vec3 paint = chaser ? glm::vec3(0.02f, 0.02f, 0.025f) : gen::pickPaint(r, model);
        if (!chaser && rng::hash(seed_, 0x7A11, std::int64_t(spawned_)) % kTaxiShare == 0)
            model = gen::Model::Taxi, paint = gen::kTaxiPaint;
        if (!chaser && l.road>=0 && lanes_->plan && !l.link && s>24. && s+60.<l.length() &&
            lanes_->plan->roads().roads[l.road].kind==town::RoadKind::Highway &&
            glm::dot(l.dir(s-15.),d)>.997 && rng::hash(seed_,0x5101,spawned_)%6==0) {
            const auto rear=p-d*12.;
            if (loaded(rear) && std::none_of(all.begin(),all.end(),[&](const auto& o) {
                return glm::distance(glm::vec2(rear),o.pos)<o.halfLength+7.f;
            })) model=gen::Model::Semi;
        }
        const gen::CarSpec spec = gen::carSpec(model,paint);
        cars_.push_back({std::make_unique<phys::Vehicle>(world_, spec, glm::dvec3(p.x, y + 0.1f, p.y),
                                                         float(std::atan2(d.x, d.y))),
                         Driver(*lanes_, lane, s, spec.wheelbase, rng::hash(seed_, 0xD21E, std::int64_t(spawned_))),
                         model, paint, {}, 0.0f, 0.0f, int(spawned_), chaser, lanes_});
        cars_.back().driver.motorwayStyle(model==gen::Model::Semi || model==gen::Model::BoxVan,
                                          unsigned(rng::hash(seed_,0x0A17,spawned_)));
        if (chaser) cars_.back().driver.chase(glm::dvec2(player.x, player.z));
        return;
    }
}

std::optional<Traffic::Taken> Traffic::takeCar(glm::vec3 feet, float reach) {
    float best = reach;
    int pick = -1;
    for (std::size_t i = 0; i < cars_.size(); ++i) {
        const Car& c = cars_[i];
        if (c.chaser || c.hostileDriver >= 0 || c.burning > 0.0f || std::abs(c.vehicle->forwardSpeed()) > kJackSpeed) continue;
        const glm::mat4 b = c.vehicle->body(1.0f);
        const glm::vec3 local = glm::transpose(glm::mat3(b)) * (feet - glm::vec3(b[3]));
        const glm::vec3 h = gen::carHalfExtents(c.model);
        const float g = glm::length(glm::max(glm::abs(glm::vec2(local.x, local.z)) - glm::vec2(h.x, h.z), glm::vec2(0.0f)));
        if (std::abs(local.y) < 2.5f && g < best) best = g, pick = int(i);
    }
    if (pick < 0) return std::nullopt;
    Car& c = cars_[std::size_t(pick)];
    const bool occupied=!gen::isBike(c.model) || !c.vehicle->riderFalls();
    if (!c.vehicle->remount()) return {};
    const glm::mat4 b = c.vehicle->body(1.0f);
                                                                 
    const glm::vec3 door = glm::vec3(b[3]) + glm::vec3(b[0]) * (gen::carHalfExtents(c.model).x + 0.6f);
    Taken t{std::move(c.vehicle), c.model, c.paint, glm::vec3(door.x, b[3].y, door.z), c.id,occupied};
    for (auto it = held_.begin(); it != held_.end();) it = it->second == c.id ? held_.erase(it) : std::next(it);
    cars_.erase(cars_.begin() + pick);
    return t;
}

void Traffic::drive(float dt) {
    for (Car& c : cars_) c.vehicle->drive(c.input, dt);
}

void Traffic::afterStep() {
    for (Car& c : cars_) c.vehicle->afterStep();
}

const Traffic::Car* Traffic::chaseCandidate(glm::vec3 from) const {
    for (const Car& c : cars_) if (c.hostileDriver >= 0) return nullptr;
    float best = 31.0f;
    const Car* pick = nullptr;
    for (const Car& c : cars_) {
        if (c.chaser || gen::isBike(c.model) || c.burning > 0.0f || glm::length(c.vehicle->velocity()) > 4.0f) continue;
        const glm::vec3 at = door(c);
        const float gap = glm::distance(at, from);
        if (std::abs(from.y - at.y) < 1.5f && gap < best) best = gap, pick = &c;
    }
    return pick;
}

glm::vec3 Traffic::door(const Car& c) {
    const glm::mat4 body = c.vehicle->body(1.0f);
    return glm::vec3(body[3]) + glm::vec3(body[0]) * (c.vehicle->spec().half.x + .55f);
}

std::optional<glm::vec3> Traffic::chaseDoor(glm::vec3 from) const {
    if (const Car* car = chaseCandidate(from)) return door(*car);
    return std::nullopt;
}

bool Traffic::boardHostile(glm::vec3 at, int variant) {
    const Car* target = chaseCandidate(at);
    if (!target || glm::distance(at, door(*target)) > 1.45f) return false;
    cars_[std::size_t(target - cars_.data())].hostileDriver = variant;
    return true;
}

std::optional<Traffic::Taken> Traffic::takeBurning(JPH::BodyID id) {
    for (auto it = cars_.begin(); it != cars_.end(); ++it) {
        if (it->vehicle->id() != id || it->vehicle->impactJoules() < phys::Vehicle::kIgniteJ) continue;
        Taken result{std::move(it->vehicle), it->model, it->paint, {}, it->id};
        std::erase_if(held_, [&](const auto& entry) { return entry.second == it->id; });
        cars_.erase(it);
        return result;
    }
    return {};
}

void Traffic::ignite(JPH::BodyID id) {
    for (Car& c : cars_)
        if (c.vehicle->id() == id && c.burning == 0.0f) c.burning = .01f;
}

void Traffic::fires(std::vector<fx::Source>& out) const {
    for (const Car& c : cars_)
        if (c.burning > 0.0f)
            out.push_back({glm::dvec3(c.vehicle->position() + glm::vec3(0, .8f, 0)),
                           c.vehicle->velocity(), c.burning < 8.0f ? 1.0f : .45f, c.burning < 8.0f ? .8f : 0.0f});
        else if (c.vehicle->impactJoules() >= phys::Vehicle::kSmokeJ)
            out.push_back({c.vehicle->precisePosition(1.) + glm::dvec3(0, .8, 0), c.vehicle->velocity(), .35f, 0.f});
}

void Traffic::draws(float alpha, std::vector<VehicleDraw>& out) const {
    for (const Car& c : cars_) {
        VehicleDraw d;
        d.model = c.model;
        d.paint = c.paint;
        d.burnt = c.burning >= 8.0f;
        d.rider = gen::isBike(c.model) && !d.burnt && !c.vehicle->riderFalls();
        d.origin = c.vehicle->precisePosition(alpha);
        glm::mat4 body = c.vehicle->body(alpha, d.origin);
        body[3] = glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);
        d.joints[0] = body;
        c.vehicle->wheelJoints(body, &d.joints[1]);
        d.sway = c.vehicle->renderSway();
        d.steer = c.vehicle->steering();
        if (d.rider) d.speedKph = 3.6f*glm::length(c.vehicle->velocity());
        out.push_back(d);
        if (auto* t=c.vehicle->trailer()) {
            d.model=t->spec().model;
            d.origin=t->precisePosition(alpha);
            d.joints[0]=t->body(alpha,d.origin);
            t->wheelJoints(d.joints[0],&d.joints[1]);
            d.sway=t->renderSway();
            out.push_back(d);
        }
    }
}

void Traffic::seats(float alpha, std::vector<Seat>& out,bool riders) const {
    for (const Car& c : cars_) if (!gen::isBike(c.model) || (riders && c.burning<8.f && !c.vehicle->riderFalls()))
        out.push_back({c.model, SeatFrame(*c.vehicle,alpha), c.id, c.vehicle->steering(), c.hostileDriver});
}

void Traffic::obstacles(std::vector<Obstacle>& out) const {
    for (const Car& c : cars_) out.push_back(obstacleOf(*c.vehicle));
}

}                      
