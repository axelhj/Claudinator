#pragma once

#include "gen/interior.hpp"
#include "vulkan_draw.hpp"

inline void interiorOpenings(vk::DrawUniforms& u, const gen::InteriorPlan& p, glm::dvec3 origin) {
    static_assert(2*(gen::kMaxBrokenPanes+1) == std::tuple_size_v<decltype(u.uOpenings)>);
    const auto add = [&](glm::vec3 at, glm::vec2 normal, float halfWidth, float height, float depth) {
        const int i = u.uOpeningCount++;
        u.uOpenings[2*i].value = {glm::vec3(p.world(at)-origin),halfWidth};
        u.uOpenings[2*i+1].value = {normal,height,depth};
    };
    add(p.door,p.front,p.aperture.x,p.aperture.y,p.aperture.z);
    const glm::vec2 right(p.front.y,-p.front.x);
    if (p.hall && p.hall->officeFace >= 0)
        add(p.hall->opening, p.hall->officeFace == 2 ? p.front : right, .91f, 2.45f, .55f);
    for (const auto& pane : p.broken) {
        const auto& f = p.floors[std::size_t(pane.floor)];
        const auto frame = footprintWalls(f.bounds.min,f.bounds.max,f.base)[std::size_t(pane.face)].frame;
        const auto& r = pane.opening;
        add(frame.at(r.centre().x,r.min.y),right*frame.out.x+p.front*frame.out.z,r.w()*.5f,r.h(),.4f);
    }
}
