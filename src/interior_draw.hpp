#pragma once

#include "gen/interior.hpp"
#include "gen/parcel_geometry.hpp"
#include "gen/office_roof.hpp"
#include "vulkan_draw.hpp"
#include "showrooms.hpp"

// The same two uniforms describe either a showroom (positive intensity)
// or a below-ground counter (negative stair height), in render-relative metres.
inline void counterLight(vk::DrawUniforms& u,glm::dvec3 at,glm::vec2 front,float lip) {
    u.uShowroom={glm::vec3(at),-lip};
    u.uShopFront=front;
}

// Each pair of stores is separated by at least 320 m. A single set of
// lighting coordinates therefore covers the whole visible display floor.
inline void showroomLight(vk::DrawUniforms& u,const std::vector<town::ShowroomSite>& shops,glm::dvec3 origin) {
    for (const auto& shop:shops) {
        const auto door=shop.door();
        const glm::vec3 at(glm::dvec3(door.x,shop.base,door.y)-origin);
        const auto offset=at-glm::vec3(u.uCameraPos);
        if (glm::dot(offset,offset)>=125.f*125.f) continue;
        u.uShowroom={at,1.f-glm::smoothstep(80.f,125.f,glm::length(offset))};
        u.uShopFront=glm::vec2(shop.front);
        return;
    }
}

inline void interiorOpenings(vk::DrawUniforms& u, const gen::InteriorPlan& p, glm::dvec3 origin, glm::vec4 reception, int detail, float visibility) {
    const auto& ground = p.floors.front();
    const float span = ground.bounds.size().x - .62f;
    const int tracks = std::clamp(int(span / 2.55f), 4, 18);
    u.uLobbyCeiling = {ground.bounds.min.x + .31f, ground.bounds.min.y + .31f,
                       span / tracks, ground.top - p.door.y - .16f};
    u.uLobbyDesk = reception;
    u.uLobbyLift = glm::vec4(0);
    if (p.shaft) {
        const float side = p.stairs && p.switchback && std::abs(p.stairs->max.y + .12f - p.shaft->max.y) < .001f
                           ? (p.stairs->centre().x > p.shaft->centre().x ? 1.f : -1.f) : 0.f;
        u.uLobbyLift = {p.shaft->centre().x, p.shaft->max.y + .16f, 1.23f, side};
    }
    // Hall doors already count against the broken-pane budget. Reserve
    // one entrance and two independent roof openings (office and hall).
    static_assert(2*(gen::kMaxBrokenPanes+3) == std::tuple_size_v<decltype(u.uOpenings)>);
    const auto add = [&](glm::vec3 at, glm::vec2 normal, float halfWidth, float height, float depth) {
        const int i = u.uOpeningCount++;
        u.uOpenings[2*i].value = {glm::vec3(p.world(at)-origin),halfWidth};
        u.uOpenings[2*i+1].value = {normal,height,depth};
    };
    // Towers have tagged lobby glass. Other buildings keep the original
    // window IDs (room lights, shop signs, glass tint) and use local bounds.
    const bool tower=p.use==gen::InteriorUse::Tower;
    // A negative ID still selects street glass. Also identify the damaged
    // building whose temporary shell the loaded interior now replaces.
    const float id=float(p.seed&0xffffffu);
    const float street=p.breaches.empty() ? -1.f : -1.f-id;
    u.uLobbyWindow={tower ? id : street,visibility,p.front};
    const auto mid=ground.bounds.centre();
    const auto at=p.world({mid.x,ground.base,mid.y})-origin;
    u.uLobbyBounds={float(at.x),float(at.z),ground.bounds.size()*.5f};
    const glm::vec2 right(p.front.y,-p.front.x);
    // Outside, only broken windows stay open. The entrance and roof close.
    if (detail>=0) {
        add(p.door,p.front,p.aperture.x,p.aperture.y,p.aperture.z);
        if (p.hall && p.hall->officeFace >= 0)
            add(p.hall->opening, p.hall->officeFace == 2 ? p.front : right, .91f, 2.45f, .55f);
        // The distant lobby preview has no stairs. Real interiors render the
        // main staircase within one floor of its landing, and the hall at all levels.
        const auto uncover = [&](const gen::Footprint& stairs, float height) {
            const auto c = stairs.centre(), half = stairs.size() * .5f;
            add({c.x,height,c.y}, p.front, half.x, .01f, half.y);
        };
        const bool hallOnly = p.hall && p.hall->officeFace < 0;
        if (!hallOnly && p.stairs && p.roofParapet > 0 && detail + 2 >= int(p.floors.size()))
            uncover(*p.stairs, p.floors.back().top);
        if (p.hall && !p.hall->workshop)
            uncover(gen::hallStairs(p.hall->bounds), p.hall->height);
    }
    for (const auto& pane : p.broken) {
        if (std::size_t(pane.floor)>=p.floors.size() || pane.face<0 || pane.face>=p.outline.sides()) continue;
        const auto& f = p.floors[std::size_t(pane.floor)];
        const auto frame=gen::parcel::walls(f.bounds,p.outline,f.base)[std::size_t(pane.face)].frame;
        const auto& r = pane.opening;
        add(frame.at(r.centre().x,r.min.y),right*frame.out.x+p.front*frame.out.z,r.w()*.5f,r.h(),.4f);
    }
}
