#include "planes.hpp"
#include "abandoned.hpp"

#include "beach_planes.hpp"
#include "gen/airfield.hpp"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

namespace {

constexpr float kPi = 3.14159265f;

float wrap(float a) { return std::remainder(a, 2.0f * kPi); }

}              

Planes::Planes(phys::World& world, const town::Plan& plan) : world_(world), plan_(plan) {
    for (const auto& field:town::abandoned::sites(plan))
        slots_.push_back({field.stand(),field.yaw(),gen::Craft::Bomber});
    for (const town::Airfield& a : plan.airfields()) {
        const float yaw = std::atan2(float(-a.side.x), float(-a.side.y));
        const auto park = [&](gen::Craft craft, glm::dvec2 at) {
            slots_.push_back({{at.x, a.height + gen::kApronLift, at.y}, yaw, craft});
        };
        const auto standard = a.military ? gen::Craft::Fighter :
                              a.businessJet || town::largeAirport(a) ? gen::Craft::Jet : gen::Craft::Cessna;
        for (int i=0;i<gen::aircraftCount(a);++i) park(standard, gen::aircraftStand(a,i));
        for (int i=0;i<gen::widebodyCount(a);++i) park(gen::Craft::Widebody, gen::widebodyStand(a,i));
        for (int i=0;i<gen::heliCount(a);++i) park(gen::Craft::Heli, gen::heliStand(a,i));
        if (a.military) park(gen::Craft::AttackHeli, gen::attackStand(a));
    }
    for (const auto& station : plan.studios()) {
        const glm::dvec2 pad = station.pad();
        slots_.push_back({{pad.x, station.roof() + 0.025, pad.y},
                          std::atan2(float(station.front.x), float(station.front.y)), gen::Craft::Heli});
    }
}

std::optional<glm::vec3> Planes::lift(glm::vec3 feet) const {
    for (const auto& station : plan_.studios()) {
        const glm::vec3 door = station.door(), exit = station.exit();
        if (glm::length(feet - door) < kLift) return exit;
        if (glm::length(feet - exit) < kLift) return door;
    }
    return std::nullopt;
}

// Keep only the nearby coast in memory. A moved aircraft remembers its
// exact home even after that beach has gone out of streaming range.
void Planes::beachSlots(glm::dvec3 focus, double radius) const {
    if (std::abs(focus.y)>radius+2.) return;
    const auto centre = glm::ivec2(glm::round(glm::dvec2(focus.x,focus.z)/town::kBeachPlanePitch));
    const int reach = int(std::ceil((radius+180.)/town::kBeachPlanePitch));
    if (centre==beachCentre_ && reach==beachRadius_) return;
    const auto inside = [](glm::ivec2 offset,int limit) {
        return std::max(std::abs(offset.x),std::abs(offset.y))<=limit;
    };
    std::erase_if(slots_,[&](const Slot& s) {
        return s.craft==gen::Craft::Ultralight && !inside(s.cell-centre,reach);
    });
    for (int z=-reach;z<=reach;++z) for (int x=-reach;x<=reach;++x) {
        const auto cell=centre+glm::ivec2(x,z);
        if (inside(cell-beachCentre_,beachRadius_)) continue;
        if (const auto site=town::beachPlane(plan_,cell)) {
            const auto dir = site->heading;
            slots_.push_back({site->position,float(std::atan2(dir.x,dir.y)),gen::Craft::Ultralight,cell});
        }
    }
    beachCentre_=centre;
    beachRadius_=reach;
}

void Planes::countrySlots(glm::dvec3 focus,double radius) const {
    const auto p=glm::dvec2(focus.x,focus.z);
    const auto first=town::layoutAt(p-radius),last=town::layoutAt(p+radius);
    std::erase_if(slots_,[&](const Slot& s) {
        return s.rural && (s.cell.x<first.x || s.cell.y<first.y || s.cell.x>last.x || s.cell.y>last.y);
    });
    if (focus.y>radius+3000.) return;
    for (int z=first.y;z<=last.y;++z) for (int x=first.x;x<=last.x;++x) {
        const glm::ivec2 cell{x,z};
        if (!town::CountryPad::candidate(plan_.seed(),cell) ||
            std::any_of(slots_.begin(),slots_.end(),[&](const auto& s){return s.rural && s.cell==cell;})) continue;
        if (const auto pad=plan_.countryPad(cell)) {
            const auto dir=pad->along();
            slots_.push_back({{pad->centre.x,pad->top,pad->centre.y},
                              float(std::atan2(dir.x,dir.y)),gen::Craft::Heli,cell,true});
        }
    }
}

void Planes::crossOcean(const Planes& old,glm::dvec3 shift) {
    const auto& craft=*old.flown();
    const auto pos=craft.precisePosition()+shift;
    auto body=std::make_unique<phys::Aircraft>(world_,craft.craft(),plan_.island(),pos,0.f);
    body->resume(craft);
    flown_=int(planes_.size());
    planes_.push_back({std::move(body),pos});
    boardingDoor_=old.boardingDoor_;
    input_=old.input_;
    camYaw_=old.camYaw_; camPitch_=old.camPitch_; camSnap_=old.camSnap_;
    lookYaw_=old.lookYaw_; lookPitch_=old.lookPitch_; lookHold_=old.lookHold_;
}

void Planes::update(glm::dvec3 focus, const std::function<bool(glm::dvec2)>& ready) {
    beachSlots(focus,kNear);
    countrySlots(focus,kNear);
    for (std::size_t i = 0; i < planes_.size();) {
        Plane& p = planes_[i];
        if (int(i) != flown_ && glm::length(p.craft->precisePosition() - focus) > kFar) {
            planes_.erase(planes_.begin() + std::ptrdiff_t(i));
            if (flown_ > int(i)) --flown_;
        } else {
            ++i;
        }
    }
    for (std::size_t s = 0; s < slots_.size(); ++s) {
        const bool there = std::any_of(planes_.begin(), planes_.end(), [&](const Plane& p) { return p.home == slots_[s].pos; });
        if (there || glm::length(slots_[s].pos - focus) > kNear || !ready({slots_[s].pos.x, slots_[s].pos.z})) continue;
        Plane p;
        p.craft = std::make_unique<phys::Aircraft>(world_, slots_[s].craft, plan_.island(), slots_[s].pos, slots_[s].yaw);
        p.home = slots_[s].pos;
        planes_.push_back(std::move(p));
    }
    // A widebody may straddle cell edges. Keep stationary airframes on
    // their stands until all gear contacts have their collision surfaces.
    // Always simulate the pilot and a moving or abandoned aircraft.
    for (auto& p:planes_) {
        auto& a=*p.craft;
        const auto supported=[&](glm::vec3 offset) {
            const auto leg=a.worldPoint(offset);
            return ready({leg.x,leg.z});
        };
        const auto& spec=a.spec();
        const bool parked=&a!=flown() && !a.crashed() &&
            (a.onGround() || glm::distance(a.precisePosition(),p.home)<.06) &&
            glm::length(a.velocity())<.65f;
        a.suspend(parked && (!supported({}) || !supported(spec.nose) || !supported(spec.mainL) ||
                            !supported({-spec.mainL.x,spec.mainL.y,spec.mainL.z})));
    }
}

void Planes::suspend() {
    for (auto& p:planes_) p.craft->suspend(true);
}

bool Planes::enter(glm::dvec3 feet) {
    for (std::size_t i = 0; i < planes_.size(); ++i) {
        const phys::Aircraft& a = *planes_[i].craft;
        if (a.crashed()) continue;
        auto door=a.spec().door;
        if (a.craft()==gen::Craft::Widebody || a.craft()==gen::Craft::Bomber) {
            const auto body=a.body(1.f);
            const auto local=glm::transpose(glm::mat3(body))*glm::vec3(feet-a.precisePosition());
            door.x=std::copysign(door.x,local.x);
            if (a.craft()==gen::Craft::Widebody) for (float z : gen::kWidebodyDoors)
                if (std::abs(local.z-z)<std::abs(local.z-door.z)) door.z=z;
        }
        if (glm::length(a.door(door)-feet)>kReach) continue;
        planes_[i].craft->suspend(false);
        boardingDoor_=door;
        flown_ = int(i);
        camSnap_ = true;
        lookYaw_ = lookPitch_ = lookHold_ = 0.0f;
        return true;
    }
    return false;
}

std::optional<glm::dvec3> Planes::leave() {
    const phys::Aircraft* a = flown();
    if (!a) return std::nullopt;
    flown_ = -1;
    input_ = {};
    return a->onGround() || a->crashed() ? a->door(boardingDoor_) : a->worldPoint(boardingDoor_);
}

const phys::Aircraft* Planes::runningJet(glm::dvec3 near, double reach) const {
    const phys::Aircraft* nearest = nullptr;
    for (const auto& p : planes_) {
        const auto& a = *p.craft;
        if (&a == flown() || a.crashed() || a.throttle() <= .005f) continue;
        if (!gen::jet(a.craft())) continue;
        const double distance = glm::distance(near, a.worldPoint(a.spec().hullCentre));
        if (distance < reach) nearest = &a, reach = distance;
    }
    return nearest;
}

void Planes::toggleGear() {
    if (flown_ >= 0) planes_[std::size_t(flown_)].craft->toggleGear();
}

void Planes::fly(float dt) {
    phys::FlightInput in = input_;
    in.piloted = true;
    for (std::size_t i = 0; i < planes_.size(); ++i) planes_[i].craft->fly(int(i) == flown_ ? in : phys::FlightInput{}, dt);
}

void Planes::afterStep(const fire::Scene* trees) {
    for (Plane& p : planes_) p.craft->afterStep(trees);
}

std::optional<Planes::WheelHit> Planes::wheelOnRay(glm::vec3 from, glm::vec3 dir, float distance) const {
    std::optional<WheelHit> hit;
    for (const Plane& p : planes_)
        if (const int wheel = p.craft->wheelOnRay(from, dir, distance); wheel >= 0)
            hit = WheelHit{p.craft.get(), wheel, distance};
    return hit;
}

const phys::Aircraft* Planes::hit(JPH::BodyID body, int joules, bool player) {
    for (auto& plane : planes_) if (plane.craft->id()==body) {
        if (plane.craft->crashed()) return nullptr;
        plane.craft->hit(joules);
        plane.playerCrash=player && plane.craft->crashed();
        return plane.craft.get();
    }
    return nullptr;
}

std::vector<const phys::Aircraft*> Planes::blast(glm::vec3 at, float radius, JPH::BodyID direct) {
    std::vector<const phys::Aircraft*> damaged;
    for (auto& plane : planes_) {
        auto& a=*plane.craft;
        if (a.crashed()) continue;
        if (a.id()==direct) {
            a.hit(phys::Aircraft::kBlastJ);
            plane.playerCrash=true;
            damaged.push_back(&a);
            plane.reported = &a != flown();
            continue;
        }
        const auto rotation=glm::mat3(a.body(1.f));
        const auto local=glm::transpose(rotation)*glm::vec3(glm::dvec3(at)-a.precisePosition());
        const auto exposed=[&](glm::vec3 centre,glm::vec3 half) {
            const auto delta=rotation*(glm::clamp(local,centre-half,centre+half)-local);
            const float distance=glm::length(delta);
            if (distance>=radius) return false;
            if (distance<.001f) return true;
            JPH::BodyID body;
            glm::vec3 point;
            return !world_.castRay(at,delta/distance,distance+.1f,body,point) || body==a.id();
        };
        const auto& spec=a.spec();
        if (exposed(spec.hullCentre,spec.hullHalf) || exposed(spec.wingCentre,spec.wingHalf)) {
            a.hit(phys::Aircraft::kBlastJ);
            plane.playerCrash=true;
            damaged.push_back(&a);
        }
    }
    return damaged;
}

std::optional<Planes::Crash> Planes::takeParkedCrash() {
    for (auto& p : planes_) {
        if (p.reported || p.craft.get()==flown() || !p.craft->crashed()) continue;
        p.reported=true;
        return Crash{p.craft->worldPoint(p.craft->spec().hullCentre),p.playerCrash};
    }
    return {};
}

std::optional<glm::dvec3> Planes::takeCrash() {
    if (flown_ < 0) return std::nullopt;
    Plane& p = planes_[std::size_t(flown_)];
    if (!p.craft->crashed() || p.reported) return std::nullopt;
    p.reported = true;
    input_ = {};
    return p.craft->precisePosition();
}

void Planes::fires(std::vector<fx::Source>& out) const {
    for (const Plane& p : planes_) {
        if (!p.craft->crashed()) continue;
        const gen::CraftSpec& s = p.craft->spec();
        fx::Source f;
        f.at = p.craft->worldPoint(s.hullCentre);
        f.vel = p.craft->velocity();
        f.smoke = 1.0f, f.fire = 1.0f;
        out.push_back(f);
    }
}

void Planes::spectator(float alpha,glm::dvec3 eye,std::vector<AircraftDraw>& out) const {
    // Keep occupied, moved or burnt aircraft in their actual poses. A free
    // camera can also reach a stand before its physics cell has streamed in.
    beachSlots(eye,kFar);
    countrySlots(eye,kFar);
    draws(alpha,out,false);
    for (std::size_t i=0;i<slots_.size();++i) {
        const auto& slot=slots_[i];
        if (glm::distance(slot.pos,eye)>kFar) continue;
        if (std::any_of(planes_.begin(),planes_.end(),[&](const auto& p){return p.home==slot.pos;})) continue;
        auto& parked=out.emplace_back();
        parked.origin=slot.pos;
        parked.craft=slot.craft;
        parked.joints.fill(glm::rotate(glm::mat4(1),slot.yaw,glm::vec3(0,1,0)));
    }
}

void Planes::draws(float alpha, std::vector<AircraftDraw>& out, bool cockpit) const {
    for (const Plane& p : planes_) {
        const phys::Aircraft& a = *p.craft;
        const gen::CraftSpec& s = a.spec();
        AircraftDraw d;
        d.craft = a.craft();
        d.burnt = a.crashed();
        d.cockpit = cockpit && &a == flown();
        const glm::mat4 world = a.body(alpha);
        d.origin = a.precisePosition(alpha);
        glm::mat4 body = world;
        body[3] = glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);
        d.joints[0] = body;
        const glm::vec3 axis = a.heli() ? glm::vec3(0, 1, 0) : glm::vec3(0, 0, 1);                          
        d.joints[1] = body * glm::translate(glm::mat4(1.0f), s.prop) * glm::rotate(glm::mat4(1.0f), a.propAngle(), axis) *
                      glm::translate(glm::mat4(1.0f), -s.prop);
        const glm::vec3 pivot = s.gearPivot();
        d.joints[2] = body * glm::translate(glm::mat4(1.0f), pivot) * glm::scale(glm::mat4(1.0f), glm::vec3(a.gear())) *
                      glm::translate(glm::mat4(1.0f), -pivot);
        for (int i = 0; i < gen::kCraftWheels; ++i) {
            glm::mat4& joint = d.joints[std::size_t(3 + i)];
            joint = d.joints[2];
            if (!a.flat(i)) continue;
            const glm::vec3 axle = gen::craftWheel(s, i).axle();
            joint = glm::translate(glm::scale(glm::translate(joint, axle),
                {1.0f, phys::Aircraft::kFlatRadius, phys::Aircraft::kFlatRadius}), -axle);
        }
        out.push_back(d);
    }
}

void Planes::camera(float alpha, glm::vec2 look, float dt, Camera& camera) {
    const phys::Aircraft* a = flown();
    if (!a) return;
    const glm::mat4 b = a->body(alpha);
    const glm::vec3 fwd = glm::normalize(glm::vec3(b[2]));
    const float flat = glm::length(glm::vec2(fwd.x, fwd.z));
    const float pitch = std::asin(std::clamp(fwd.y, -1.0f, 1.0f));
    const float ease = camSnap_ ? 1.0f : std::min(1.0f, 4.0f * dt);
                                                                 
    if (camSnap_ && flat < 0.1f) camYaw_ = std::atan2(b[0].z, b[0].x) + kPi;
    else if (flat > 0.1f) {
        const float yaw = std::atan2(fwd.x, -fwd.z);
        camYaw_ += wrap(yaw - camYaw_) * ease * (camSnap_ ? 1.0f : glm::smoothstep(0.1f, 0.35f, flat));
    }
    camPitch_ += (0.8f * pitch - camPitch_) * ease;
    camSnap_ = false;
    if (look != glm::vec2(0.0f)) {
        lookYaw_ = wrap(lookYaw_ + look.x * Camera::kMouseSensitivity);
        lookPitch_ = std::clamp(lookPitch_ - look.y * Camera::kMouseSensitivity, -1.2f, 1.2f);
        lookHold_ = 15.0f;
    } else {
        const float held = std::min(dt, lookHold_);
        lookHold_ -= held;
        const float decay = std::exp(-(dt - held));
        lookYaw_ *= decay;
        lookPitch_ *= decay;
    }
    const float y = camYaw_ + lookYaw_, p = std::clamp(camPitch_ + lookPitch_ - 0.12f, -1.4f, 1.4f);
    const glm::vec3 dir(std::sin(y) * std::cos(p), std::sin(p), -std::cos(y) * std::cos(p));
    float size = a->craft() == gen::Craft::Widebody ? 5.3f :
                       a->craft() == gen::Craft::Bomber ? 1.93f :
                       a->craft() == gen::Craft::Ultralight ? .73f :
                       gen::propPlane(a->craft()) || a->heli() ? 1.f : 1.6f;
    if (a->craft()==gen::Craft::Bomber && a->altitude()<12.f) {
        // Stay inside the shed until the tail has passed the doors.
        const auto pos=a->precisePosition(alpha);
        for (const auto& field:town::abandoned::sites(plan_)) {
            const double range=glm::distance(field.hangar(),glm::dvec2(pos.x,pos.z));
            if (range<66.) size=std::lerp(.75f,size,float(glm::smoothstep(15.,66.,range)));
        }
    }
    const glm::vec3 pivot = a->heli() ? glm::vec3(0.0f, 1.2f, 0.0f) : glm::mat3(b) * a->rollCentre();
    camera.place(a->precisePosition(alpha) + glm::dvec3(pivot - dir * (15.0f * size) + glm::vec3(0.0f, 2.3f * size, 0.0f)));
    camera.yaw = y;
    camera.pitch = p;
}
