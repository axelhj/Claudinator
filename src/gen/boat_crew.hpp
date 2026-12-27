#pragma once
#include "anim/human_mesh.hpp"
#include "anim/poser.hpp"
#include "gen/shapes.hpp"
#include "rng.hpp"

#include <glm/gtc/matrix_transform.hpp>

namespace gen {
using Grips = std::array<glm::vec3,2>;

// Bake the same articulated mesh and materials as pedestrians into the
// cached launch. The controls are built from the posed hands.
inline Grips boatCrew(Out& out, glm::vec3 seat, bool rowing, std::uint64_t seed) {
    auto look = anim::randomLook(rng::hash(seed,0xC2E7),seed%3 ? anim::Sex::Male : anim::Sex::Female);
    look.build.height = 1.68f + .024f*float(seed%6);
    look.top = rowing ? anim::Top::Polo : anim::Top::Flannel;
    look.topColor = rowing ? glm::vec3(.16f,.34f,.43f) : glm::vec3(.53f,.16f,.063f);
    look.bottom = anim::Bottom::Jeans;
    look.bottomColor = {.045f,.084f,.133f};
    look.beard = false;
    look.hair = rowing ? anim::Hair::Bun : anim::Hair::Short;
    look.hat = rowing ? anim::Hat::None : anim::Hat::Cap;
    look.hatColor = {.068f,.093f,.12f};
    look.shoes = anim::Shoes::Boots;
    const auto rig = anim::humanRig(look.build);
    anim::posing::Poser pose(rig,look.build);
    using namespace anim::bone;
    pose.hips({0,.108f-pose.joint(Hips).y,0},anim::posing::euler(0));
    pose.torso(rowing ? .14f : .07f,0);
    if (rowing) pose.rot(Head,anim::posing::euler(.08f,.48f));
    for (int i : {0,1}) {
        const float side = i ? 1.f : -1.f;
        pose.leg(i,{side*.139f,rowing ? -.255f : -.39f,rowing ? -.67f : -.44f},.12f);
        pose.arm(i,rowing ? .38f : .53f,rowing ? -.14f : .015f,rowing ? 1.15f : .99f);
    }
    const auto global = anim::globals(rig,pose.pose);
    auto transform = glm::translate(glm::mat4(1),seat);
    if (!rowing) transform = glm::rotate(transform,3.14159265f,glm::vec3(0,1,0));
    std::vector<glm::mat4> skin;
    anim::skinMatrices(rig,global,transform,skin);
    for (const auto& v : anim::humanMesh(look)) {
        glm::mat4 m(0);
        for (int i=0;i<4;++i) if (v.weights[i]>0) m+=skin[v.joints[i]]*v.weights[i];
        out.push_back({glm::vec3(m*glm::vec4(v.pos,1)),glm::normalize(glm::mat3(m)*v.normal),
                       v.uv,v.color,std::uint32_t(v.material),v.windowId});
    }
    const auto palm = [&](int hand) {
        return glm::vec3(transform*global[hand]*glm::vec4(0,-.076f,0,1));
    };
    return {palm(HandL),palm(HandR)};
}
}
