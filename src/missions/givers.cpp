#include "missions/givers.hpp"

#include "gen/road_mesh.hpp"

#include <algorithm>
#include <cmath>

namespace missions {

void Givers::update(const Director& d, const town::Plan& plan, glm::dvec2 player, float dt) {
    std::vector<int> wanted;
    if (!d.run())
        for (const Mission& m : d.missions())
            if (m.series != Series::Taxi && !d.progress().passed(plan.island().seed(), m.id) &&
                glm::length(m.start - player) < kRange)
                wanted.push_back(m.id);
    // Drop those no longer wanted, add the new ones.
    std::erase_if(givers_, [&](const Giver& g) { return std::find(wanted.begin(), wanted.end(), g.id) == wanted.end(); });
    for (const int id : wanted) {
        if (std::any_of(givers_.begin(), givers_.end(), [&](const Giver& g) { return g.id == id; })) continue;
        const Mission& m = d.missions()[std::size_t(id)];
        const int variant = People::giver(int(m.series));
        const double y = gen::roadHeight(plan.island(), m.start) + gen::kKerbHeight;
        givers_.push_back({id, variant, {m.start.x, y, m.start.y}, float(std::atan2(m.facing.x, -m.facing.y)),
                           anim::Animator(people_.rig(variant))});
    }
    for (Giver& g : givers_) g.animator.update({}, dt);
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
        one.clear();
        g.animator.skin(g.yaw, one);
        one.back() = glm::mat4(0.0f);  // no item
        joints.insert(joints.end(), one.begin(), one.end());
        feet.push_back(g.feet);
        variants.push_back(g.variant);
    }
}

}  // namespace missions
