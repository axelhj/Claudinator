#include "people.hpp"

#include "anim/field_kit.hpp"
#include "missions/mission.hpp"
#include "rng.hpp"

#include <glm/gtc/matrix_transform.hpp>

#include <cmath>

namespace {

anim::Look playerLook() {                                      
    anim::Look l = anim::randomLook(rng::hash(7, 0x9A7E), anim::Sex::Male);
    l.build = {anim::Sex::Male, 1.82f, 1.0f};
    l.skin = {0.66f, 0.42f, 0.3f};
    l.hair = anim::Hair::Short, l.hairColor = {0.04f, 0.025f, 0.015f}, l.hat = anim::Hat::None, l.beard = false;
    l.top = anim::Top::Flannel, l.topColor = {0.4f, 0.03f, 0.03f};
    l.bottom = anim::Bottom::Jeans, l.bottomColor = {0.045f, 0.07f, 0.15f};
    l.shoes = anim::Shoes::Boots, l.shoeColor = {0.12f, 0.06f, 0.03f};
    return l;
}

}              

People::People(std::uint64_t seed) {
    looks_.push_back(playerLook());
    for (int i = 1; i < kVariants; ++i)
        looks_.push_back(anim::randomLook(rng::hash(seed, 0x9E091E, i), i % 2 ? anim::Sex::Female : anim::Sex::Male));
    for (int s = 0; s < kGivers; ++s) {                                                          
        anim::Look l = anim::randomLook(rng::hash(seed, 0x61BE5, s), s % 2 ? anim::Sex::Female : anim::Sex::Male);
        l.build.girth = 1.18f;
        l.top = anim::Top::Blazer, l.topColor = missions::seriesColour(missions::Series(s)) * 0.8f;
        l.accent = {0.92f, 0.92f, 0.9f};
        l.bottom = anim::Bottom::Chinos, l.bottomColor = {0.06f, 0.06f, 0.07f};
        l.shoes = anim::Shoes::Smart, l.shoeColor = {0.04f, 0.03f, 0.03f};
        l.hat = anim::Hat::None;
        looks_.push_back(l);
    }
    for (const anim::Look& l : looks_) {
        anim::Rig rig = anim::humanRig(l.build);
        rig.vertices = anim::humanMesh(l);
        rigs_.push_back(std::move(rig));
        close_.push_back(anim::humanMesh(l, kCloseDetail));
    }
    // Keep serving personnel out of the street crowd and mission giver pools.
    for (int i = 0; i < military::kit::kLooks; ++i) {
        const auto& look = looks_.emplace_back(military::kit::uniform(seed, i));
        auto& rig = rigs_.emplace_back(anim::humanRig(look.build));
        rig.vertices = military::kit::dressed(look, i, false);
        close_.push_back(military::kit::dressed(look, i, true));
    }
}

void lineup(const People& people, glm::dvec3 centre, float yaw, float time, std::vector<int>& variants,
            std::vector<glm::dvec3>& feet, std::vector<glm::mat4>& joints, bool playerOnly) {
    const glm::dvec3 right(std::cos(yaw), 0.0, std::sin(yaw)), ahead(std::sin(yaw), 0.0, -std::cos(yaw));
    const glm::mat4 turn = playerOnly ? glm::mat4(1.0f) : glm::rotate(glm::mat4(1.0f), -yaw - 3.14159265f, glm::vec3(0, 1, 0));                
    std::vector<glm::mat4> skin;
    for (int v = 0; v < (playerOnly ? 1 : People::kVariants); ++v) {
        const anim::Rig& rig = people.rig(v);
        anim::Pose pose = anim::restPose(rig);
        const int clip = rig.clip(v % 2 ? "Walking" : "Idle");
        anim::sample(rig.clips[std::size_t(clip)], time + 0.37f * float(v), true, pose);
        anim::skinMatrices(rig, anim::globals(rig, pose), turn, skin);
        skin.push_back(glm::mat4(0.0f));            
        joints.insert(joints.end(), skin.begin(), skin.end());
        constexpr int kRow = People::kVariants / 2;                                     
        feet.push_back(playerOnly ? centre : centre + right * (0.8 * (double(v % kRow) - 0.5 * (kRow - 1)) + 0.4 * (v / kRow)) +
                       ahead * (3.0 * (v / kRow)));
        variants.push_back(v);
    }
}
