#pragma once

#include <glm/glm.hpp>

#include <cmath>
#include <initializer_list>
#include <cstdint>

namespace battle {

// Shared metres for the rendered trench, terrain cut, collision shell,
// ladder and troop paths. +Z points over the breastwork toward the front.
struct Dugout {
    std::uint32_t key=0;
    glm::dvec3 centre{};
    glm::dvec2 front{0,1};
    int seats=5;
    bool shelter=false,wall=false,bags=false,plate=false;
    glm::dvec2 right() const { return {front.y,-front.x}; }
    glm::dvec3 world(glm::vec3 p) const {
        const auto v=right()*double(p.x)+front*double(p.z);
        return centre+glm::dvec3(v.x,p.y,v.y);
    }
    glm::vec3 local(glm::dvec3 worldPoint) const {
        const auto p=worldPoint-centre;
        const glm::dvec2 v(p.x,p.z);
        return {float(glm::dot(v,right())),float(p.y),float(glm::dot(v,front))};
    }
    float floor(float x) const { return -1.55f*glm::clamp((10.f-std::abs(x))*.25f,0.f,1.f); }
    glm::vec3 seat(int i) const {
        return {i%2 ? -2.88f : 2.88f,-4.55f,-1.35f-(i/2)*1.24f};
    }
    bool near(glm::dvec3 point,double margin=0.) const {
        const auto p=local(point);
        return std::abs(p.x)<10.+margin && std::abs(p.z)<1.+margin;
    }
    // A separating-axis test keeps neighbouring houses on angled streets intact.
    bool intersects(glm::dvec2 at,glm::dvec2 facing,glm::dvec2 half) const {
        const glm::dvec2 across(facing.y,-facing.x);
        const auto overlaps=[&](glm::dvec2 extent,double shift) {
            const auto v=at-glm::dvec2(centre.x,centre.z)-front*shift;
            for (auto axis : {front,right(),facing,across}) {
                const auto reach=glm::abs(glm::dot(front,axis))*extent.y+glm::abs(glm::dot(right(),axis))*extent.x
                    +glm::abs(glm::dot(facing,axis))*half.y+glm::abs(glm::dot(across,axis))*half.x;
                if (glm::abs(glm::dot(v,axis))>=reach) return false;
            }
            return true;
        };
        return overlaps({10.3,1.35},0.) || (shelter && overlaps({3.65,3.7},-2.35));
    }
    bool operator==(const Dugout&) const = default;
};

}
