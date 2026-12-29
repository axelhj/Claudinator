#include "boarding.hpp"

#include "gen/car.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace boarding {

namespace {

constexpr float kPi = std::numbers::pi_v<float>;
constexpr float kFaceCar = 0.5f * kPi, kFaceAhead = kPi, kFaceOut = 1.5f * kPi;

float ease(float x) {
    x = std::clamp(x, 0.0f, 1.0f);
    return x * x * (3.0f - 2.0f * x);
}

                               
float facing(glm::vec3 d) { return std::atan2(-d.x, -d.z); }

                                                                                            
glm::vec3 stepPath(glm::vec3 seat, glm::vec3 outside, float sillX, float u) {
    const glm::vec3 mid(sillX, std::max(seat.y - 0.2f, 0.25f), glm::mix(seat.z, outside.z, 0.5f));
    const float a = ease(u);
    return a < 0.5f ? glm::mix(seat, mid, a * 2.0f) : glm::mix(mid, outside, a * 2.0f - 1.0f);
}

}              

Sequence::Sequence(gen::Model m) {
    const gen::CarCabin c = gen::carCabin(m);
    seat_ = c.seat;
    if ((bike_=gen::isBike(m))) {
        stand_={.64f,0,seat_.z};
        pulled_={-1.10f,0,seat_.z};
        return;
    }
    stand_ = {c.hinge.x + 0.5f, 0.0f, c.doorBack - 0.15f};                                                
    pulled_ = {c.hinge.x + 1.0f, 0.0f, c.seat.z};
}

Sequence Sequence::seated(gen::Model m) { return Sequence(m); }

Sequence Sequence::in(gen::Model m, glm::vec3 from, bool jack) {
    Sequence s(m);
    s.jack_ = jack;
    s.stage_ = Stage::Walk;
                                                                                
    const glm::vec3 h = gen::carHalfExtents(m);
    const float end = (from.z >= 0.0f ? 1.0f : -1.0f) * (h.z + 0.6f), side = h.x + 0.6f;
    from.y = 0.0f;
    s.path_.push_back(from);
    if (from.x < -0.6f * h.x) s.path_.push_back({-side, 0.0f, end});                               
    if (from.x < 0.6f * h.x) s.path_.push_back({side, 0.0f, end});
    s.path_.push_back(s.stand_);
    for (std::size_t i = 1; i < s.path_.size(); ++i) s.pathLength_ += glm::distance(s.path_[i - 1], s.path_[i]);
    if (s.pathLength_ < 0.05f) s.next();
    return s;
}

Sequence Sequence::out(gen::Model m) {
    Sequence s(m);
    s.stage_ = Stage::OpenOut;
    return s;
}

float Sequence::span() const {
    switch (stage_) {
        case Stage::Walk: return pathLength_ / kWalk;
        case Stage::Open: case Stage::OpenOut: return kOpen;
        case Stage::PullOut: return kPull;
        case Stage::In: case Stage::Out: return kStep;
        case Stage::Shut: case Stage::ShutOut: return kShut;
        default: return 0.0f;
    }
}

void Sequence::next() {
    t_ = 0.0f;
    switch (stage_) {
        case Stage::Walk: stage_ = bike_ ? (jack_ ? Stage::PullOut : Stage::In) : Stage::Open; break;
        case Stage::Open: stage_ = jack_ ? Stage::PullOut : Stage::In; break;
        case Stage::PullOut: stage_ = Stage::In, pending_ = true; break;
        case Stage::In: stage_ = bike_ ? Stage::Seated : Stage::Shut; break;
        case Stage::Shut: stage_ = Stage::Seated; break;
        case Stage::OpenOut: stage_ = Stage::Out; break;
        case Stage::Out: stage_ = Stage::ShutOut; break;
        case Stage::ShutOut: stage_ = Stage::Done; break;
        default: break;
    }
}

void Sequence::update(float dt) {
    if (stage_ == Stage::Seated || stage_ == Stage::Done) return;
    t_ += dt;
    while (stage_ != Stage::Seated && stage_ != Stage::Done && t_ >= span()) {
        const float over = t_ - span();
        next();
        t_ = over;
    }
}

float Sequence::door() const {
    if (bike_) return 0.f;
    const float u = span() > 0.0f ? t_ / span() : 1.0f;
    switch (stage_) {
        case Stage::Open: case Stage::OpenOut: return ease(u);
        case Stage::PullOut: case Stage::In: case Stage::Out: return 1.0f;
        case Stage::Shut: case Stage::ShutOut: return 1.0f - ease(u);
        default: return 0.0f;
    }
}

Person Sequence::player() const {
    const float u = span() > 0.0f ? std::clamp(t_ / span(), 0.0f, 1.0f) : 1.0f;
    const float sill = stand_.x - 0.6f;
    Person p;
    switch (stage_) {
        case Stage::Walk: {
            float d = u * pathLength_;
            for (std::size_t i = 1; i < path_.size(); ++i) {
                const float len = glm::distance(path_[i - 1], path_[i]);
                if (d <= len || i + 1 == path_.size()) {
                    p.at = glm::mix(path_[i - 1], path_[i], len > 1e-4f ? std::min(d / len, 1.0f) : 1.0f);
                    p.yaw = facing(path_[i] - path_[i - 1]);
                    if (bike_ && i+1==path_.size()) {
                        const float end=jack_ ? kFaceCar : kFaceAhead;
                        p.yaw+=std::remainder(end-p.yaw,2.f*kPi)*ease(1.f-(len-d)/.45f);
                    }
                    break;
                }
                d -= len;
            }
            p.speed = kWalk;
            return p;
        }
        case Stage::Open: case Stage::PullOut:
            if (bike_) {
                const float push=ease(u*4.f)*(1.f-ease((u-.53f)/.37f));
                const auto at=stand_+glm::vec3(-.14f*push,-.055f*push,.09f*push);
                return {at,glm::mix(kFaceCar,kFaceAhead,ease((u-.65f)/.35f)),anim::Act::Reach,push};
            }
            p.at = stand_, p.yaw = kFaceCar, p.act = anim::Act::Reach, p.phase = stage_ == Stage::Open ? u : 1.0f;
            return p;
        case Stage::In: case Stage::Out: {
            const float a = stage_ == Stage::In ? u : 1.0f - u;                           
            if (bike_) return {glm::mix(stand_,seat_,ease(a)),kFaceAhead,anim::Act::GetIn,a};
            p.at = stepPath(seat_, stand_, sill, 1.0f - a);
            p.yaw = stage_ == Stage::In ? glm::mix(kFaceCar, kFaceAhead, ease(a * 1.4f)) : glm::mix(kFaceOut, kFaceAhead, ease(a * 1.4f));
            p.act = anim::Act::GetIn, p.phase = a;
            return p;
        }
        case Stage::ShutOut: case Stage::Done:
            p.at = stand_, p.yaw = kFaceOut;
            return p;
        default:                          
            p.at = seat_, p.yaw = kFaceAhead, p.act = anim::Act::Sit;
            return p;
    }
}

std::optional<Person> Sequence::driver() const {
    if (stage_ != Stage::PullOut) return std::nullopt;
    const float u = std::clamp(t_ / kPull, 0.0f, 1.0f);
    Person p;
    if (bike_) return Person{glm::mix(seat_,pulled_,ease(u)),kFaceAhead,anim::Act::GetIn,1.f-u};
    p.at = stepPath(seat_, pulled_, stand_.x - 0.6f, u);
    p.yaw = glm::mix(kFaceAhead, kFaceOut, ease(u * 1.4f));
    p.act = anim::Act::GetIn, p.phase = 1.0f - u;
    return p;
}

std::optional<Person> Sequence::takeDriverOut() {
    if (!pending_ || handed_) return std::nullopt;
    handed_ = true;
    Person p;
    p.at = pulled_, p.yaw = kFaceOut;
    return p;
}

}                       
