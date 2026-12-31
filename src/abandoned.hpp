#pragma once

#include <glm/glm.hpp>

#include <cmath>
#include <span>

namespace town {
class Plan;

namespace abandoned {

// Longitudinal coordinates increase from the hangar toward the clear departure.
struct Field {
    glm::dvec2 centre{}, along{1.,0.}, side{0.,1.};
    double height=0.;
    static constexpr double length=480., width=22., floorLift=.08;
    static constexpr double bay=-263., halfDepth=15., halfWidth=18., eaves=9.;
    glm::dvec2 at(double u,double v) const { return centre+along*u+side*v; }
    glm::dvec2 local(glm::dvec2 p) const {
        return {glm::dot(p-centre,along),glm::dot(p-centre,side)};
    }
    glm::dvec2 hangar() const { return at(bay,0.); }
    glm::dvec3 stand() const {
        const auto p=hangar();
        return {p.x,height+floorLift,p.y};
    }
    float yaw() const { return float(std::atan2(along.x,along.y)); }
    bool covers(glm::dvec2 p,double margin=0.) const {
        if (std::abs(p.x-centre.x)>425.+margin || std::abs(p.y-centre.y)>425.+margin) return false;
        const auto q=local(p);
        return q.x>=-310.-margin && q.x<=405.+margin && std::abs(q.y)<=44.+margin;
    }
    bool paved(glm::dvec2 p,double margin=0.) const {
        const auto q=local(p);
        return q.x>=bay-halfDepth-margin && q.x<=length*.5+margin &&
               std::abs(q.y)<=(q.x<-length*.5+margin ? halfWidth : width*.5)+margin;
    }
};

std::span<const Field> sites(const Plan& plan);

} // namespace abandoned
} // namespace town
