#pragma once

#include "vehicle.hpp"

struct SeatFrame {
    glm::dvec3 origin;
    glm::mat4 body;

    SeatFrame(const phys::Vehicle& car,float alpha)
        : origin(car.precisePosition(alpha)),body(car.visualBody(alpha,origin)) {}
    SeatFrame(glm::dvec3 centre,glm::mat4 orientation) : origin(centre),body(orientation) {}
    glm::dvec3 at(glm::vec3 local={}) const {
        return origin+glm::dvec3(body*glm::vec4(local,1.f));
    }
};
