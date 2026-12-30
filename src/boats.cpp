#include "boats.hpp"

#include "plan.hpp"
#include "rng.hpp"
#include "sea.hpp"
#include "river_boats.hpp"
#include "shipping.hpp"

#include <algorithm>
#include <cmath>

namespace sea {

static double water(const town::Plan& plan, glm::dvec2 p, float seconds) {
    if (const auto level = plan.island().inlandWaterLevel(p)) return *level;
    return height(p,seconds);
}

glm::dvec2 slip(const town::Harbour& marina, gen::BoatKind kind) {
    return marina.at(kind == gen::BoatKind::Sail ? 13.9 : -22.1, 81.5);
}

Boats::Boats(phys::World& world, const town::Plan& plan) : world_(world), plan_(plan), shipping_(plan) {
    auto fleet = riverFleet(plan);
    river_ = std::move(fleet.runs);
    for (const auto& b : fleet.berths) slots_.push_back({b.kind,b.seed,b.at,b.heading,{},{},true});
    for (const auto& dock : plan.island().islets().docks()) {
        const auto kind=dock.seed%5<2 ? gen::BoatKind::Rowboat :
                        dock.seed%5<4 ? gen::BoatKind::Fishing : gen::BoatKind::Motor;
        slots_.push_back({kind,dock.seed,dock.berth(),dock.out,{},{},true});
    }
    for (const auto& harbour : plan.harbours()) {
        if (harbour.terminal()) continue;
        const auto add = [&](gen::BoatKind kind, glm::dvec2 at, std::uint64_t id) {
            slots_.push_back({kind, rng::hash(plan.seed(), 0xB047D, id), at, harbour.sea, {}, {}, true});
        };
        for (const auto kind : {gen::BoatKind::Motor, gen::BoatKind::Sail})
            add(kind, slip(harbour, kind), std::uint64_t(kind));
        for (const float pier : town::kMarinaPiers)
            for (int row = 0; row < town::kMarinaBerthRows; ++row)
                for (const int side : {-1, 1}) {
                    if (side == -1 && row == town::kMarinaBerthRows - 1 && (pier == -19.0f || pier == 17.0f)) continue;
                    const auto kind = (row + (side == 1)) % 2 == 0 ? gen::BoatKind::Motor : gen::BoatKind::Sail;
                    const auto at = harbour.at(pier + side * 4.5, town::marinaFinger(row) + 6.7);
                    add(kind, at, rng::hash(plan.seed(), 0xB047, int(pier), row, side));
                }
    }
}

bool Boats::enter(glm::dvec3 feet, float seconds) {
    if (driven_) return false;
    Slot* best = nullptr;
    double reach = 4.65;
    for (Slot& s : slots_) {
        const auto p = s.body ? s.body->precisePosition() : glm::dvec3(s.at.x, s.grounded ? s.grounded->origin.y : water(plan_,s.at,seconds), s.at.y);
        const double distance = glm::distance(glm::dvec2(p.x, p.z), glm::dvec2(feet.x, feet.z));
        if (distance < reach && std::abs(feet.y - (p.y + gen::boatSize(s.kind).deck)) < 1.65f &&
            (!s.body || glm::length(s.body->velocity()) < 2.0f)) {
            best = &s;
            reach = distance;
        }
    }
    if (!best) return false;
    if (!best->body) {
        const auto p = best->at;
        const float y = best->grounded ? float(best->grounded->origin.y) : water(plan_,p,seconds);
        best->body = std::make_unique<phys::Boat>(world_, best->kind,
            glm::dvec3(p.x, y, p.y), float(std::atan2(best->heading.x, best->heading.y)));
    }
    best->moored = false;
    driven_ = best->body.get();
    return true;
}

void Boats::crossOcean(const Boats& old,glm::dvec3 shift) {
    for (const Slot& slot:old.slots_) if (slot.body.get()==old.driven_) {
        const auto pos=old.driven_->precisePosition()+shift;
        auto body=std::make_unique<phys::Boat>(world_,slot.kind,pos,0.f);
        body->resume(*old.driven_);
        driven_=body.get();
        slots_.push_back({slot.kind,slot.seed,{pos.x,pos.z},slot.heading,std::move(body)});
        return;
    }
}

bool Boats::hijack(float seconds) {
    if (!driven_) return false;
    const auto transfer = shipping_.takeMotor(driven_->precisePosition(), driven_->velocity(), seconds);
    if (!transfer) return false;
    const BoatDraw& pose = transfer->pose;
    const glm::dvec2 heading(pose.rotation[2].x, pose.rotation[2].z);
    auto body = std::make_unique<phys::Boat>(world_, pose.kind, pose.origin,
                                            float(std::atan2(heading.x, heading.y)), transfer->velocity);
    driven_ = body.get();
    slots_.push_back({pose.kind, pose.seed, {pose.origin.x, pose.origin.z}, heading, std::move(body)});
    return true;
}

std::optional<glm::dvec3> Boats::leave() {
    if (!driven_) return {};
    const auto p = driven_->precisePosition();
    const glm::mat4 body = driven_->body(1.0f);
    const glm::dvec3 right(body[0]), forward(body[2]);
    const double side = gen::boatSize(driven_->kind()).beam * 0.5 + 0.8;
    glm::dvec3 exit = p + right * side + glm::dvec3(0.0, 0.65, 0.0);
    double best = 30.0;
    if (glm::length(driven_->velocity()) < 2.1f)
        for (double lateral : {-3.6, -2.0, 2.0, 3.6})
            for (double longitudinal : {-2.65, 0.0, 2.65}) {
                auto reach = p + right * lateral + forward * longitudinal;
                const float floor = world_.groundBelow(reach.x, reach.z, float(p.y) + 2.6f, 0.15f);
                if (floor <= .15f || floor <= plan_.island().inlandWaterLevel({reach.x,reach.z}).value_or(0.)) continue;
                reach.y = floor + 0.06f;
                const double distance = glm::distance(p, reach);
                if (distance < best) best = distance, exit = reach;
            }
    driven_ = nullptr;
    return exit;
}

void Boats::stream(glm::dvec2 focus, float seconds) {
    for (Slot& s : slots_) {
        if (!s.body) {
            if (s.moored && glm::distance(s.at, focus) < 110.0)
                s.body = std::make_unique<phys::Boat>(world_, s.kind,
                    glm::dvec3(s.at.x, water(plan_,s.at,seconds), s.at.y), float(std::atan2(s.heading.x, s.heading.y)));
            continue;
        }
        if (s.body.get() == driven_) continue;
        const auto p = s.body->precisePosition();
        const glm::dvec2 at(p.x, p.z);
        if (glm::distance(at, focus) < 225.0) continue;
        if (s.moored) { s.body.reset(); continue; }
        s.at = at;
        const auto f = s.body->forward();
        const glm::dvec2 forward(f.x, f.z);
        if (glm::dot(forward, forward) > 1e-6) s.heading = glm::normalize(forward);
        const float draft = gen::boatSize(s.kind).draft * 0.79f;
        s.grounded.reset();
        if (plan_.island().ground(at) + draft >= water(plan_,at,seconds) - 0.04f) {
            const auto body = s.body->body(1.0f);
            s.grounded = BoatDraw{s.kind, s.seed, p, glm::mat4(glm::mat3(body)), s.body->sailAngle()};
        }
        s.body.reset();
    }
}

void Boats::step(const phys::DriveInput& in, float seconds) {
    for (const Slot& s : slots_) {
        if (!s.body) continue;
        if (s.moored) s.body->moor(s.at, s.heading);
        s.body->step(s.body.get() == driven_ ? in : phys::DriveInput{.brake = true}, seconds, &plan_.island());
    }
}

void Boats::afterStep(float seconds) {
    for (const Slot& s : slots_)
        if (s.body) s.body->afterStep();
    std::erase_if(wake_, [seconds](const BoatWake& w) { return seconds - w.seconds >= 5.0f; });
    if (!driven_) return;
    const auto p = driven_->precisePosition();
    const auto f = driven_->forward(), v = driven_->velocity();
    const glm::vec2 flat(f.x, f.z);
    if (glm::dot(flat, flat) < 1e-6f) return;
    const glm::vec2 along = glm::normalize(flat);
    const glm::dvec2 stern = glm::dvec2(p.x, p.z) - glm::dvec2(along) * (0.44 * gen::boatSize(driven_->kind()).length);
    const float speed = glm::length(glm::vec2(v.x, v.z));
    if (speed < 1.3f || (!wake_.empty() && glm::distance(wake_.back().position, stern) < 2.8)) return;
    if (plan_.island().inlandWaterLevel(stern)) return;
    if (wake_.size() == kWakeSamples) wake_.erase(wake_.begin());
    wake_.push_back({stern, along, seconds, glm::clamp(speed / 10.0f, 0.0f, 1.0f)});
}

void Boats::draws(glm::dvec3 eye, float alpha, float seconds, std::vector<BoatDraw>& out, bool cockpit) const {
    shipping_.draws(eye, seconds, out);
    for (const auto& route : river_) {
        if (glm::distance(glm::dvec2(eye.x,eye.z),route.path.front()) > 1650.) continue;
        const double arc = route.phase + seconds * route.speed;
        const auto p = route.at(arc);
        const auto dir = glm::normalize(route.at(arc+1.)-route.at(arc-1.));
        if (const auto level = plan_.island().inlandWaterLevel(p))
            out.push_back(inlandPose(route.kind,route.seed,p,dir,*level,true));
    }
    for (const Slot& s : slots_) {
        if (!s.body) {
            if (glm::distance(glm::dvec2(eye.x, eye.z), s.at) < 1400.0) {
                if (s.grounded) out.push_back(*s.grounded);
                else if (const auto level = plan_.island().inlandWaterLevel(s.at))
                    out.push_back(inlandPose(s.kind,s.seed,s.at,s.heading,*level,false));
                else out.push_back(boatAt(s.kind,s.seed,s.at,s.heading,seconds));
            }
            continue;
        }
        const glm::mat4 m = s.body->body(alpha);
        const auto p = s.body->precisePosition(alpha);
        if (glm::distance(eye, p) < 1400.0)
            out.push_back({s.kind, s.seed, p, glm::mat4(glm::mat3(m)), s.body->sailAngle(), cockpit && s.body.get() == driven_});
    }
}

}                  
