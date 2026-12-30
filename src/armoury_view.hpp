#pragma once

#include "armoury_visit.hpp"
#include "views.hpp"

namespace views {

inline View armouryView(View v,const town::Plan& plan) {
    const auto sample=weapons::shop::sample(plan);
    if (!sample) return v;
    const auto& s=sample->site;
    const auto pose=[&](glm::vec3 local) {
        const auto p=s.world(local,sample->origin);
        const auto q=glm::dvec2(glm::vec2(p.x,p.z));
        return glm::vec3(q.x,p.y-plan.island().ground(q),q.y);
    };
    const std::string_view name=v.name;
    if (name=="gun-front") return {v.name,pose({7.6f,s.facadeBase+1.6f,s.facade+5.25f}),
                                   pose({1.6f,s.facadeBase+2.85f,s.facade+.77f}),69.f};
    if (name=="gun-alley") return {v.name,pose({-6.3f,s.lip+1.74f,-3.36f}),pose({.8f,s.lip+.71f,-.2f}),71.f};
    if (name=="gun-steps") return {v.name,pose({-3.92f,s.lip+1.49f,-.98f}),pose({1.f,1.8f,-.82f}),76.f};
    return {v.name,pose({2.51f,1.62f,.35f}),pose({-.3f,1.37f,3.54f}),72.f};
}
}
