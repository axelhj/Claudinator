#pragma once

#include <glm/glm.hpp>

namespace gen::armoury {

// The wide court reserves the back of the street wing for the stair.
// A cut belongs to just one terrain mesh, even at rotated plot edges.
inline constexpr float halfRun=3.35f, width=1.95f;
inline constexpr float ceiling=2.53f, left=-3.85f, right=3.85f, depth=4.88f;

// Cell-local metres relative to the centre of the back wall at shop
// floor height. Positive Z enters the shop, X follows the descending run.
inline constexpr float start=-3.11f, end=1.58f, doorLeft=1.71f, doorRight=3.11f;
struct Site {
    glm::vec2 at,front;
    float floor,lip,rim,facade,facadeBase;
    int steps;
    glm::vec2 side() const { return {front.y,-front.x}; }
    glm::vec3 local(glm::dvec3 feet,glm::dvec2 origin) const {
        const auto d=glm::vec2(glm::dvec2(feet.x,feet.z)-origin)-at;
        return {glm::dot(d,side()),float(feet.y-floor),glm::dot(d,front)};
    }
    glm::vec3 point(glm::vec3 q) const {
        const auto d=at+side()*q.x+front*q.z;
        return {d.x,q.y+floor,d.y};
    }
    glm::dvec3 world(glm::vec3 q,glm::dvec2 origin) const {
        return glm::dvec3(point(q))+glm::dvec3(origin.x,0,origin.y);
    }
    bool inside(glm::vec3 q) const {
        if (q.y<-.35f) return false;
        if (q.z<0.f) return q.z> -width && std::abs(q.x)<halfRun && q.y<rim+.29f;
        return q.y<ceiling && q.x>=left && q.x<=right && q.z<depth;
    }
    bool counter(glm::vec3 q) const {
        return q.y>=-.18f && q.y<.58f && q.x> -2.97f && q.x<2.63f && q.z>1.45f && q.z<3.07f;
    }
};

} // namespace gen::armoury
