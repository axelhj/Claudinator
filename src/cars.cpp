#include "cars.hpp"
#include "gen/cinders.hpp"
#include "traffic/traffic.hpp"
#include "gen/parking_pose.hpp"
#include "rng.hpp"

#include <Jolt/Physics/Body/BodyCreationSettings.h>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace {

                                                                                       
JPH::Quat parkedRotation(const gen::Plant& p) {
    return JPH::Quat::sRotation(JPH::Vec3::sAxisY(),p.yaw) *
           JPH::Quat::sRotation(JPH::Vec3::sAxisX(),p.pitch) *
           JPH::Quat::sRotation(JPH::Vec3::sAxisZ(),p.roll);
}

gen::Plant supportedPose(const phys::World& world, gen::Plant p, glm::dvec3 slot) {
    gen::Plant pose = p;
    const auto front = glm::dvec2(std::sin(p.yaw),std::cos(p.yaw));
    const auto orientation = parkedRotation(p);
    bool supported = true;
    gen::seatParkedCar(pose,[&](double x,double z) {
        const auto q = glm::dvec2(slot.x,slot.z) + glm::dvec2(front.y,-front.x)*x + front*z;
        const float h = p.pos.y + (orientation*JPH::Vec3(float(x),0,float(z))).GetY();
        const float y = world.groundBelow(q.x,q.y,h+.31f,h-.31f);
        if (y <= h-.31f) supported = false;
        return y;
    });
    return supported ? pose : p;
}

std::array<glm::mat4, 4> restingWheels(gen::Model m) {
    const gen::CarSpec s = gen::carSpec(m);
    std::array<glm::mat4, 4> w{};
    for (int i = 0; i < 4; ++i) {
        const bool left = i % 2 == 0;
        const glm::vec3 at(gen::isBike(m) ? 0.f : left ? s.track : -s.track, s.wheelR, i < 2 ? s.wheelbase * 0.5f : -s.wheelbase * 0.5f);
        w[std::size_t(i)] = glm::translate(glm::mat4(1.0f), at) *
                            (left ? glm::mat4(1.0f) : glm::rotate(glm::mat4(1.0f), std::numbers::pi_v<float>, glm::vec3(0, 1, 0)));
    }
    return w;
}

}              

Cars::~Cars() {
    driven_.clear();
    for (auto& [k, list] : cells_)
        for (Parked& p : list) {
            world_.bodies().RemoveBody(p.body);
            world_.bodies().DestroyBody(p.body);
        }
}

std::uint64_t Cars::slotKey(glm::dvec3 p) {
    return rng::hash(0x5C07, std::lround(p.x * 10.0), std::lround(p.y * 10.0), std::lround(p.z * 10.0)) &
           ((1ull << 63) - 1);
}

void Cars::addCell(const gen::CellColliders& c) {
    std::vector<Parked>& list = cells_[grid::key(c.cell)];
    const glm::dvec2 o = grid::cellOrigin(c.cell);
    JPH::BodyInterface& bi = world_.bodies();
    for (const gen::Plant& plant : c.cars) {
        const glm::dvec3 slot(o.x + plant.pos.x, plant.pos.y, o.y + plant.pos.z);
        if (taken_.contains(slotKey(slot))) continue;
                                                                                
        const gen::CarSpec s = gen::carSpec(plant.model);
        auto shape = phys::carCollisionShape(s, 0.0f);
        JPH::BodyCreationSettings b(shape, JPH::RVec3(slot.x, slot.y + 0.02, slot.z),
                                    parkedRotation(plant),
                                    JPH::EMotionType::Dynamic, phys::layers::kMoving);
        b.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
        b.mMassPropertiesOverride.mMass = s.mass;
        b.mFriction = 0.6f;
        b.mUserData = phys::tag::kCar;
        gen::Plant world = plant;
        world.pos = glm::vec3(slot);
        list.push_back({world, slot, bi.CreateAndAddBody(b, JPH::EActivation::DontActivate), c.cell});
    }
}

void Cars::dropCell(grid::CellCoord cell) {
    const auto it = cells_.find(grid::key(cell));
    if (it == cells_.end()) return;
    for (Parked& p : it->second) {
        world_.bodies().RemoveBody(p.body);
        world_.bodies().DestroyBody(p.body);
    }
    cells_.erase(it);
    refreshHidden();
}

bool Cars::enter(glm::vec3 feet, float reach) {
    if (driving()) return false;
                                                                             
    const auto gap = [&](glm::vec3 pos, glm::quat rot, gen::Model m) {
        const glm::vec3 local = glm::conjugate(rot) * (feet - pos);
        const glm::vec3 h = gen::carHalfExtents(m);
        const glm::vec2 d = glm::max(glm::abs(glm::vec2(local.x, local.z)) - glm::vec2(h.x, h.z), glm::vec2(0.0f));
        return std::abs(local.y) < 2.5f ? glm::length(d) : 1e9f;
    };
    float best = reach;
    int bestDriven = -1;
    Parked* bestParked = nullptr;
    for (std::size_t i = 0; i < driven_.size(); ++i) {
        if (driven_[i].burnt) continue;
        const glm::mat4 b = driven_[i].vehicle->body(1.0f);
        const float g = gap(glm::vec3(b[3]), glm::quat_cast(b), driven_[i].model);
        if (g < best && driven_[i].vehicle->canRemount()) best = g, bestDriven = int(i);
    }
    JPH::BodyInterface& bi = world_.bodies();
    for (auto& [k, list] : cells_)
        for (Parked& p : list) {
            const JPH::Quat q = bi.GetRotation(p.body);
            const float g = gap(phys::toGlm(bi.GetPosition(p.body)),
                                glm::quat(q.GetW(), q.GetX(), q.GetY(), q.GetZ()), p.plant.model);
            if (g < best) best = g, bestParked = &p, bestDriven = -1;
        }
    if (bestParked) bestDriven = promote(*bestParked);
    if (bestDriven>=0 && !driven_[bestDriven].vehicle->remount()) return false;
    driving_ = bestDriven;
    return driving();
}

int Cars::promote(Parked p) {
                                                                              
    JPH::BodyInterface& bi = world_.bodies();
    const auto pos = bi.GetPosition(p.body);
    const bool moved = p.moved || bi.IsActive(p.body);
    const auto rotation = bi.GetRotation(p.body);
    const auto linear = bi.GetLinearVelocity(p.body), angular = bi.GetAngularVelocity(p.body);
    const auto pose = moved ? p.plant : supportedPose(world_,p.plant,p.slot);
    for (auto& [k, list] : cells_) std::erase_if(list, [&](const Parked& q) { return q.body == p.body; });
    bi.RemoveBody(p.body);
    bi.DestroyBody(p.body);
    taken_.insert(slotKey(p.slot));
    const glm::dvec3 at(pos.GetX(), moved ? pos.GetY() : pose.pos.y, pos.GetZ());
    auto vehicle = std::make_unique<phys::Vehicle>(world_,gen::carSpec(p.plant.model,p.plant.tint),at,
                                                  moved ? rotation : parkedRotation(pose));
    if (moved) bi.SetLinearAndAngularVelocity(vehicle->id(),linear,angular);
    driven_.push_back({std::move(vehicle),p.plant.model,p.plant.tint,slotKey(p.slot),p.slot,p.plant,p.cell});
    refreshHidden();
    return int(driven_.size()) - 1;
}

void Cars::adopt(std::unique_ptr<phys::Vehicle> vehicle, gen::Model model, glm::vec3 paint, bool drive) {
    if (drive && driving()) return;
                                                                   
    driven_.push_back({std::move(vehicle), model, paint, (std::uint64_t(1) << 63) | ++adopted_, {}});
    if (drive) driving_ = int(driven_.size()) - 1;
}

void Cars::adoptWreck(std::unique_ptr<phys::Vehicle> vehicle,glm::vec3 paint,float age) {
    const auto model=vehicle->spec().model;
    adopt(std::move(vehicle),model,paint,false);
    auto& d=driven_.back();
    d.burnt=d.patrolWreck=true;
    d.damage=1.f;
    d.smoke=kFireAfter+kBurnTime+age;
}

void Cars::transferDriver(const Cars& from,glm::dvec3 position) {
    if (driving() || !from.driving()) return;
    const auto& original=from.driven_[std::size_t(from.driving_)];
    const auto axis=original.vehicle->body(1.f)[2];
    auto copy=std::make_unique<phys::Vehicle>(world_,original.vehicle->spec(),position,std::atan2(axis.x,axis.z));
    if (position==original.vehicle->precisePosition()) copy->resume(*original.vehicle);
    adopt(std::move(copy),original.model,original.paint);
    auto& arrived=driven_[std::size_t(driving_)];
    arrived.damage=original.damage;
    arrived.smoke=original.smoke;
    arrived.burnt=original.burnt;
}

glm::vec3 Cars::leave() {
    if (!driving()) return glm::vec3(0.0f);
    const phys::Vehicle& v = *driven_[std::size_t(driving_)].vehicle;
    driving_ = -1;
    const glm::vec3 side = glm::vec3(v.body(1.0f) * glm::vec4(v.spec().half.x + 0.6f, 0.0f, 0.4f, 1.0f));
    const float y = world_.groundBelow(side.x, side.z, side.y + 3.0f, side.y - 5.0f);
    return {side.x, y + 0.05f, side.z};
}

void Cars::drive(const phys::DriveInput& in, float dt) {
    for (std::size_t i = 0; i < driven_.size(); ++i)                                     
        driven_[i].vehicle->drive(int(i) == driving_ ? in : phys::DriveInput{0.0f, 0.0f, true}, dt);
}

phys::Vehicle* Cars::target(JPH::BodyID id) {
    for (Driven& d : driven_)
        if (d.vehicle->id() == id) return d.burnt ? nullptr : d.vehicle.get();
    for (auto& [key, list] : cells_)
        for (const Parked& p : list)
            if (p.body == id) return driven_[std::size_t(promote(p))].vehicle.get();
    return nullptr;
}

void Cars::wakeInBlast(glm::dvec3 centre,float radius,bool eraseSlots) {
    std::vector<Parked> hit;
    for (const auto& [key,list]:cells_) for (const auto& p:list)
        if (glm::distance(centre,phys::fromJoltPos(world_.bodies().GetPosition(p.body)))<radius)
            hit.push_back(p);
    for (const auto& p:hit) promote(p);
    if (!eraseSlots) return;
    for (auto& d:driven_) if (d.slotPosition) {
        const auto v=*d.slotPosition-centre;
        if (v.x*v.x+v.z*v.z<=radius*radius) d.restoreSlot=false;
    }
}

void Cars::ignite(JPH::BodyID id,traffic::Traffic& traffic,bool directBlast) {
    // Keep the original body. A burning traffic car must survive despawning
    // and run the same burn timer, blast and wreck transition as a parked car.
    if (auto t=traffic.takeForFire(id)) adopt(std::move(t->vehicle),t->model,t->paint,false);
    const auto* v = target(id);
    if (!v) return;
    for (Driven& d : driven_) if (d.vehicle.get()==v) {
        if (directBlast) {
            d.smoke=kFireAfter+kBurnTime;
            explode(d,true);
        } else d.smoke=std::max(d.smoke,kFireAfter);
        return;
    }
}

void Cars::hurt(const std::vector<phys::Crash>& crashes, float dt) {
    for (Driven& d : driven_) {
        const JPH::BodyID id = d.vehicle->id();
        for (const phys::Crash& c : crashes)
            if (c.a == id || c.b == id) {
                d.damage += std::max(c.speed - 4.0f, 0.0f) / kWreck;
                if (c.speed > kSmokeSpeed && d.smoke < 0.0f) d.smoke = 0.0f;
            }
        const int impact = d.vehicle->impactJoules();
        if (impact >= phys::Vehicle::kIgniteJ) d.smoke = std::max(d.smoke,kFireAfter);
        if (impact >= phys::Vehicle::kBlastJ) d.smoke = std::max(d.smoke,kFireAfter+kBurnTime);
        if (d.smoke >= 0.0f) d.smoke += dt;
        if (!d.burnt && d.smoke >= kFireAfter + kBurnTime) explode(d);
        d.tipped = d.vehicle->body(1.0f)[1].y < 0.4f ? d.tipped + dt : 0.0f;
        if (d.tipped > kTippedTime) d.damage = 1.0f;
        d.damage = std::min(d.damage, 1.0f);
    }
}

void Cars::explode(Driven& d,bool reported) {
    d.burnt = true;
    d.damage = 1.0f;
    const bool driven = driving() && &driven_[std::size_t(driving_)] == &d;
    const glm::vec3 out = driven ? leave() : glm::vec3(0.0f);                                    
                                                                                
    const float a = float(rng::hash(d.slot, 0xB1A5) % 6283u) * 0.001f;
    const glm::vec3 axis(std::cos(a), 0.0f, std::sin(a));
    world_.bodies().AddLinearAndAngularVelocity(d.vehicle->id(), JPH::Vec3(0.0f, 7.5f, 0.0f), phys::toJolt(axis * 2.5f));
    // A direct warhead already owns the flash, sound and shock wave.
    // Preserve driver ejection when a player boards before impact.
    if (!reported || driven) blasts_.push_back({d.vehicle->position(), d.slot, driven, out, reported});
}

float Cars::smoking(std::uint64_t id) const {
    for (const Driven& d : driven_)
        if (d.slot == id) return d.smoke < 0 && d.vehicle->impactJoules() >= phys::Vehicle::kSmokeJ ? 0.f : d.smoke;
    return -1.0f;
}

void Cars::fires(std::vector<fx::Source>& out) const {
    for (const Driven& d : driven_) {
        if (d.smoke < 0.0f && d.vehicle->impactJoules() < phys::Vehicle::kSmokeJ) continue;
        const glm::vec3 h = gen::carHalfExtents(d.model);
        const glm::mat4 body = d.vehicle->body(1.0f);
        const glm::vec3 engine(body * glm::vec4(0.0f, h.y * 1.6f, h.z * 0.6f, 1.0f));                     
        fx::Source s;
        s.at = glm::dvec3(engine);
        s.vel = d.vehicle->velocity();
        s.smoke = std::min(0.35f + std::max(d.smoke,0.f) / kFireAfter, 1.0f);
        s.fire = d.smoke >= kFireAfter ? std::min((d.smoke - kFireAfter) / 1.5f, 1.0f) : 0.0f;
        if (d.burnt) {                                                                      
            const float after = d.smoke - kFireAfter - kBurnTime;
            s.fire = std::max(0.6f - after / 25.0f * 0.6f, 0.0f);
            s.smoke = gen::cinders::smoke(after);
            if (s.smoke<=0.f) continue;
        }
        out.push_back(s);
    }
}

float Cars::damage(std::uint64_t id) const {
    for (const Driven& d : driven_)
        if (d.slot == id) return std::min(1.f, d.damage + float(d.vehicle->impactJoules()) / phys::Vehicle::kBlastJ);
    return 1.0f;
}

void Cars::afterStep(fx::Particles* effects) {
    for (Driven& d : driven_) d.vehicle->afterStep(effects);
}

void Cars::update(glm::vec3 focus) {
    bool changed = false;
    JPH::BodyInterface& bi = world_.bodies();
    for (auto& [k, list] : cells_)
        for (Parked& p : list)
            if (!p.moved && bi.IsActive(p.body)) p.moved = changed = true;
    for (std::size_t i = driven_.size(); i-- > 0;) {
        if (int(i) == driving_ || glm::distance(driven_[i].vehicle->position(), focus) < kFarAway) continue;
        auto& d = driven_[i];
        taken_.erase(d.slot);
        if (d.restoreSlot && d.slotPosition && cells_.contains(grid::key(d.cell))) {
            gen::CellColliders slot;
            slot.cell = d.cell;
            const auto o = grid::cellOrigin(d.cell);
            d.original.pos = glm::vec3(*d.slotPosition - glm::dvec3(o.x,0.,o.y));
            slot.cars.push_back(d.original);
            addCell(slot);
        }
        driven_.erase(driven_.begin() + std::ptrdiff_t(i));
        if (driving_ > int(i)) --driving_;
        changed = true;
    }
    if (changed) refreshHidden();
}

void Cars::refreshHidden() {
    hidden_.clear();
    for (auto& [k, list] : cells_)
        for (const Parked& p : list)
            if (p.moved) hidden_.push_back(p.slot);
    for (const Driven& d : driven_)
        if (d.slotPosition) hidden_.push_back(*d.slotPosition);
}

void Cars::obstacles(std::vector<traffic::Obstacle>& out) const {
    const auto& bi=world_.bodies();
    const auto add=[&](JPH::BodyID id,gen::Model model,bool player=false) {
        const auto body=bi.GetWorldTransform(id);
        const auto p=phys::toGlm(body.GetTranslation()),v=phys::toGlm(bi.GetLinearVelocity(id));
        const auto axis=body.GetAxisZ();
        const glm::vec2 f(axis.GetX(),axis.GetZ());
        const auto h=gen::carHalfExtents(model);
        out.push_back({{p.x,p.z},glm::length(f)>1e-6f ? glm::normalize(f) : glm::vec2(0,1),{v.x,v.z},h.z,h.x,p.y,player});
    };
    for (const auto& d:driven_) add(d.vehicle->id(),d.model,d.vehicle.get()==driven());
    for (const auto& d:driven_) if (auto* t=d.vehicle->trailer()) add(t->id(),t->spec().model);
    for (const auto& [key,list]:cells_) for (const auto& p:list)
        if (p.moved) add(p.body,p.plant.model);
}

void Cars::draws(float alpha, std::vector<VehicleDraw>& out) const {
    const auto damage=[&](const Driven& d) {
        out.back().burnt=d.burnt;
        out.back().patrol=d.patrolWreck;
        if (d.burnt) out.back().burnAge=std::max(0.f,d.smoke-kFireAfter-kBurnTime);
    };
    const auto add = [&](gen::Model m, glm::vec3 paint, glm::dvec3 origin, glm::mat4 body, const std::array<glm::mat4, 4>& wheels) {
        VehicleDraw d;
        d.model = m;
        d.paint = paint;
        d.origin = origin;
        body[3] = glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);
        d.joints[0] = body;
        for (int i = 0; i < 4; ++i) d.joints[std::size_t(i) + 1] = body * wheels[std::size_t(i)];
        out.push_back(d);
    };
    for (const Driven& d : driven_) {
        const auto origin = d.vehicle->precisePosition(alpha);
        add(d.model, d.paint, origin, d.vehicle->body(alpha, origin), d.vehicle->wheels());
        damage(d);
        out.back().sway = d.vehicle->renderSway();
        out.back().steer = d.vehicle->steering();
        out.back().liftAngle = d.vehicle->liftAngle();
        if (gen::isBike(d.model) || gen::isFormula(d.model)) out.back().speedKph = 3.6f*glm::length(d.vehicle->velocity());
        if (gen::isBike(d.model)) out.back().riderShift = d.vehicle->riderShift(alpha);
        d.vehicle->wheelJoints(out.back().joints[0], &out.back().joints[1]);               
    }
    for (const Driven& d : driven_) {
        if (const auto* t=d.vehicle->trailer()) {
            const auto o=t->precisePosition(alpha);
            add(t->spec().model,d.paint,o,t->body(alpha,o),t->wheels());
            damage(d);
        }
    }
    const JPH::BodyInterface& bi = world_.bodies();
    for (const auto& [k, list] : cells_)
        for (const Parked& p : list) {
            if (!p.moved) continue;
            const JPH::RVec3 x = bi.GetPosition(p.body);
            const JPH::Quat q = bi.GetRotation(p.body);
            const glm::mat4 body = glm::mat4_cast(glm::quat(q.GetW(), q.GetX(), q.GetY(), q.GetZ()));
            add(p.plant.model, p.plant.tint, {x.GetX(), x.GetY(), x.GetZ()}, body, restingWheels(p.plant.model));
        }
}
