#include "missions/givers.hpp"

#include "gen/road_mesh.hpp"
#include "rng.hpp"

#include <algorithm>
#include <cmath>

namespace missions {

void Givers::update(const Director& d, const town::Plan& plan, glm::dvec2 player, float speed, bool driving,
                    float dt, bool taxi) {
    std::vector<int> wanted;
    if (!d.run())
        for (const Mission& m : d.missions())
            if ((m.series != Series::Taxi || taxi) && d.offered(m) && glm::length(m.start - player) < kRange)
                wanted.push_back(m.id);
    // Drop those no longer wanted, add the new ones.
    std::erase_if(givers_, [&](const Giver& g) { return std::find(wanted.begin(), wanted.end(), g.id) == wanted.end(); });
    for (const int id : wanted) {
        if (std::any_of(givers_.begin(), givers_.end(), [&](const Giver& g) { return g.id == id; })) continue;
        const Mission& m = d.missions()[std::size_t(id)];
        // A fare is a passer-by.
        const int variant = m.series == Series::Taxi ? 1 + int(rng::hash(std::uint64_t(id), 0xFA2E) % (People::kVariants - 1))
                                                     : People::giver(int(m.series));
        const double y = gen::roadHeight(plan.island(), m.start) + gen::kKerbHeight;
        // Even series have a man (a low voice), odd a woman.
        const float u = float(rng::hash(std::uint64_t(id), 0x701CE) % 1000) / 1000.0f;
        const float pitch = int(m.series) % 2 ? 195.0f + 40.0f * u : 100.0f + 35.0f * u;
        givers_.push_back({id, variant, {m.start.x, y, m.start.y}, float(std::atan2(m.facing.x, -m.facing.y)), pitch,
                           anim::Animator(people_.rig(variant)), m.series == Series::Taxi});
    }
    // Talks: begin after standing still close by; end on moving off (or a run starting).
    time_ += dt;
    stopped_ = speed < 1.0f ? stopped_ + dt : 0.0f;
    int close = near(player, driving ? kCarReach : kTalkReach);
    if (close >= 0 && d.missions()[std::size_t(close)].series == Series::Taxi) close = -1;  // fares get in
    if (talking_ < 0 && close >= 0 && stopped_ > kStop) {
        talking_ = close, time_ = 0.0f;
        std::uint64_t seed = 0;
        float pitch = 0.0f;
        voice(seed, pitch);
        babble_.emplace(seed, pitch);
    }
    glm::dvec3 feet;
    float yaw = 0.0f;
    if (talking_ >= 0 && (!where(talking_, feet, yaw) || glm::length(glm::dvec2(feet.x, feet.z) - player) > kLeave))
        talking_ = -1;
    if (talking_ < 0) babble_.reset();
    jaw_ = babble_ ? babble_->openness(time_) : 0.0f;
    const int beat = int(time_ / 1.1f);  // gestures change every 1.1 s
    for (Giver& g : givers_) {
        anim::Talk t;
        if (g.id == talking_) {
            const std::uint64_t h = rng::hash(std::uint64_t(g.id), beat);
            t = {jaw_, (h & 3) == 0 ? 1.0f : 0.0f, (h & 3) != 1 ? 1.0f : 0.0f};
        }
        g.animator.setTalk(t);
        g.animator.update({}, dt);
    }
}

bool Givers::shot(glm::dvec3& eye, glm::dvec3& target) const {
    glm::dvec3 feet;
    float yaw = 0.0f;
    if (talking_ < 0 || !where(talking_, feet, yaw)) return false;
    // In front of the giver at chest height; looking a little to their left of them, so they
    // stand in the left part of the picture.
    const glm::dvec3 ahead(std::sin(yaw), 0.0, -std::cos(yaw)), right(std::cos(yaw), 0.0, std::sin(yaw));
    eye = feet + ahead * 2.1 + glm::dvec3(0.0, 1.55, 0.0);
    target = feet + glm::dvec3(0.0, 1.5, 0.0) - right * 0.45;
    return true;
}

bool Givers::voice(std::uint64_t& seed, float& pitch) const {
    for (const Giver& g : givers_)
        if (g.id == talking_) {
            seed = rng::hash(std::uint64_t(g.id), 0xB0CA1), pitch = g.pitch;
            return true;
        }
    return false;
}

int Givers::near(glm::dvec2 p, double reach) const {
    int best = -1;
    for (const Giver& g : givers_) {
        const double d = glm::length(glm::dvec2(g.feet.x, g.feet.z) - p);
        if (d < reach) reach = d, best = g.id;
    }
    return best;
}

bool Givers::where(int id, glm::dvec3& feet, float& yaw) const {
    for (const Giver& g : givers_)
        if (g.id == id) {
            feet = g.feet, yaw = g.yaw;
            return true;
        }
    return false;
}

void Givers::draws(std::vector<int>& variants, std::vector<glm::dvec3>& feet, std::vector<glm::mat4>& joints) const {
    std::vector<glm::mat4> one;
    for (const Giver& g : givers_) {
        if (g.id != talking_ && !g.fare) continue;  // unseen till the cutscene
        one.clear();
        g.animator.skin(g.yaw, one);
        one.back() = glm::mat4(0.0f);  // no item
        joints.insert(joints.end(), one.begin(), one.end());
        feet.push_back(g.feet);
        variants.push_back(g.variant);
    }
}

}  // namespace missions
