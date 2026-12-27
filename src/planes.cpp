#include "planes.hpp"

#include "gen/airfield.hpp"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

namespace {

constexpr float kPi = 3.14159265f;

float wrap(float a) { return std::remainder(a, 2.0f * kPi); }

}              

Planes::Planes(phys::World& world, const town::Plan& plan) : world_(world), plan_(plan) {
    for (const town::Airfield& a : plan.airfields()) {
        Slot s;
        s.yaw = std::atan2(float(-a.side.x), float(-a.side.y));                      
        s.craft = a.military ? gen::Craft::Fighter : (a.businessJet || town::largeAirport(a)) ? gen::Craft::Jet : gen::Craft::Cessna;
        for (int i=0;i<gen::aircraftCount(a);++i) {
            const auto at=gen::aircraftStand(a,i);
            s.pos = {at.x, a.height + gen::kApronLift, at.y};
            slots_.push_back(s);
        }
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

void Planes::update(glm::dvec3 focus, const std::function<bool(glm::dvec2)>& ready) {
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
        const bool there = std::any_of(planes_.begin(), planes_.end(), [&](const Plane& p) { return p.slot == int(s); });
        if (there || glm::length(slots_[s].pos - focus) > kNear || !ready({slots_[s].pos.x, slots_[s].pos.z})) continue;
        Plane p;
        p.craft = std::make_unique<phys::Aircraft>(world_, slots_[s].craft, plan_.island(), slots_[s].pos, slots_[s].yaw);
        p.slot = int(s);
        planes_.push_back(std::move(p));
    }
}

bool Planes::enter(glm::dvec3 feet) {
    for (std::size_t i = 0; i < planes_.size(); ++i) {
        const phys::Aircraft& a = *planes_[i].craft;
        if (a.crashed() || glm::length(a.door() - feet) > kReach) continue;
        flown_ = int(i);
        camSnap_ = true;
        lookYaw_ = lookPitch_ = 0.0f;
        return true;
    }
    return false;
}

std::optional<glm::dvec3> Planes::leave() {
    const phys::Aircraft* a = flown();
    if (!a) return std::nullopt;
    flown_ = -1;
    input_ = {};
    return a->onGround() || a->crashed() ? a->door() : a->worldPoint(a->spec().door);
}

void Planes::toggleGear() {
    if (flown_ >= 0) planes_[std::size_t(flown_)].craft->toggleGear();
}

void Planes::fly(float dt) {
    phys::FlightInput in = input_;
    in.piloted = true;
    for (std::size_t i = 0; i < planes_.size(); ++i) planes_[i].craft->fly(int(i) == flown_ ? in : phys::FlightInput{}, dt);
}

void Planes::afterStep() {
    for (Plane& p : planes_) p.craft->afterStep();
}

std::optional<Planes::WheelHit> Planes::wheelOnRay(glm::vec3 from, glm::vec3 dir, float distance) const {
    std::optional<WheelHit> hit;
    for (const Plane& p : planes_)
        if (const int wheel = p.craft->wheelOnRay(from, dir, distance); wheel >= 0)
            hit = WheelHit{p.craft.get(), wheel, distance};
    return hit;
}

std::optional<glm::dvec3> Planes::takeCrash() {
    if (flown_ < 0) return std::nullopt;
    Plane& p = planes_[std::size_t(flown_)];
    if (!p.craft->crashed() || p.reported) return std::nullopt;
    // Report the blast once. The pilot stays seated through the fade.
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
    lookYaw_ = wrap(lookYaw_ + look.x * Camera::kMouseSensitivity);
    lookPitch_ = std::clamp(lookPitch_ - look.y * Camera::kMouseSensitivity, -1.2f, 1.2f);
    if (look == glm::vec2(0.0f)) lookYaw_ *= 1.0f - std::min(1.0f, dt), lookPitch_ *= 1.0f - std::min(1.0f, dt);
    const float y = camYaw_ + lookYaw_, p = std::clamp(camPitch_ + lookPitch_ - 0.12f, -1.4f, 1.4f);
    const glm::vec3 dir(std::sin(y) * std::cos(p), std::sin(p), -std::cos(y) * std::cos(p));
    const float size = a->craft() == gen::Craft::Cessna || a->heli() ? 1.0f : 1.6f;
    const glm::vec3 pivot = a->heli() ? glm::vec3(0.0f, 1.2f, 0.0f) : glm::mat3(b) * a->rollCentre();
    camera.place(a->precisePosition(alpha) + glm::dvec3(pivot - dir * (15.0f * size) + glm::vec3(0.0f, 2.3f * size, 0.0f)));
    camera.yaw = y;
    camera.pitch = p;
}
