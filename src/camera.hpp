                                                                     
                                                                                  
#pragma once

#include "terrain.hpp"
#include "flight_horizon.hpp"
#include "grid.hpp"

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

struct CameraInput {
    glm::vec3 move{0.0f};                                              
    glm::vec2 look{0.0f};                                            
    bool fast = false;
    bool faster = false;                                                                       
};

struct Camera {
    static constexpr float kEyeHeight = 1.7f;                                     
    static constexpr float kWalkSpeed = 5.0f;                      
    static constexpr float kFlySpeed = 50.0f;                                                                
    static constexpr float kMouseSensitivity = 0.0025f;                      
    static constexpr float kMaxPitch = 1.55f;
    static constexpr float kNear = 0.1f, kFar = 70000.0f;                                                        

    glm::vec3 pos{0.0f, kEyeHeight, 0.0f};
    float yaw = 0.0f;              
    float pitch = 0.0f;                        
    float fovY = glm::radians(60.0f);
    bool walk = false;
    float speedScale = 1.0f;                         
    const terrain::Island* ground = nullptr;                                             

    glm::dvec3 precisePosition() const { return pos == published_ ? precise_ : glm::dvec3(pos); }
    void place(glm::dvec3 at) { precise_ = at; pos = published_ = glm::vec3(at); }

    glm::dvec2 travelHalf{1e9};

                                                                                
    void scaleSpeed(float notches) {
        speedScale = std::clamp(speedScale * std::pow(1.25f, notches), 0.05f, 50.0f);
    }

    glm::vec3 forward() const {
        return {std::cos(pitch) * std::sin(yaw), std::sin(pitch),
                -std::cos(pitch) * std::cos(yaw)};
    }
    glm::vec3 right() const { return {std::cos(yaw), 0.0f, std::sin(yaw)}; }

    void lookAt(glm::dvec3 target) {
        const auto offset = target - precisePosition();
        if (glm::dot(offset, offset) < 1e-12) return;
        const glm::vec3 d(glm::normalize(offset));
        pitch = std::asin(std::clamp(d.y, -1.0f, 1.0f));
        yaw = std::atan2(d.x, -d.z);
    }

    glm::mat4 viewRotation() const {
        const auto f = forward(), r = right(), u = glm::cross(r, f);
        return {{r.x, u.x, -f.x, 0}, {r.y, u.y, -f.y, 0}, {r.z, u.z, -f.z, 0}, {0, 0, 0, 1}};
    }

    glm::mat4 view() const { return glm::translate(viewRotation(), -pos); }
                                                                                                
                                                                                 
    glm::mat4 proj(float aspect) const {
        return glm::perspectiveRH_ZO(fovY, aspect, far(), kNear);
    }
                                                                             
    float far() const {
        const float sky=float(world::flightHorizon(pos.y)+10000.);
        return std::clamp(std::max(pos.y*12.f,sky),kFar,1100000.f);
    }

    void update(const CameraInput& in, float dt) {
        yaw += in.look.x * kMouseSensitivity;
        pitch = std::clamp(pitch - in.look.y * kMouseSensitivity, -kMaxPitch, kMaxPitch);

        glm::vec3 v;
        float speed;
        if (walk) {
            const glm::vec3 flatForward{std::sin(yaw), 0.0f, -std::cos(yaw)};
            v = flatForward * in.move.z + right() * in.move.x;
            speed = kWalkSpeed * (in.fast ? 2.0f : 1.0f);
        } else {
            v = forward() * in.move.z + right() * in.move.x + glm::vec3(0, in.move.y, 0);
            speed = kFlySpeed * speedScale * (in.faster ? (in.fast ? 3000.0f : 300.0f) : in.fast ? 6.0f : 1.0f);
        }
        const float len = glm::length(v);
        if (len > 1.0f) v /= len;                             
        glm::dvec3 next = precisePosition() + glm::dvec3(v) * double(speed) * double(dt);
        next.x = std::clamp(next.x, -travelHalf.x + 1.0, travelHalf.x - 1.0);
        next.z = std::clamp(next.z, -travelHalf.y + 1.0, travelHalf.y - 1.0);
        if (walk) next.y = groundAt(next.x, next.z) + kEyeHeight;
        place(next);
    }

    void mapJump(glm::dvec2 at, const terrain::Island& from, const terrain::Island& to) {
        const auto surface = [](const terrain::Island& land, glm::dvec2 p) {
            return std::max({0.0, land.ground(p), land.inlandWaterLevel(p).value_or(0.0)});
        };
        const auto eye = precisePosition();
        const double clearance = std::max(2.0, eye.y - surface(from, {eye.x, eye.z}));
        place({at.x, surface(to, at) + clearance, at.y});
    }

    void keepAboveGround(const terrain::Island& land) {
        const auto eye = precisePosition();
        const glm::dvec2 p(eye.x, eye.z);
        constexpr double clearance = .36;
        const double sampled = land.ground(p);
        if (eye.y > sampled + 16.) return;
        const auto origin = grid::tileOrigin(grid::tileAt(p.x, p.y));
        constexpr double step = grid::kTileSize;
        const auto f = (p - origin) / step;
        const double b = land.ground(origin + glm::dvec2(step, 0));
        const double d = land.ground(origin + glm::dvec2(0, step));
        const double triangle = f.x + f.y <= 1.
            ? (1.-f.x-f.y) * land.ground(origin) + f.x*b + f.y*d
            : (f.x+f.y-1.) * land.ground(origin + step) + (1.-f.y)*b + (1.-f.x)*d;
        const double floor = std::max(sampled, triangle) + clearance;
        if (eye.y < floor) place({eye.x, floor, eye.z});
    }

    float groundAt(double x, double z) const {
        return ground ? float(ground->ground({x, z})) : 0.0f;
    }

private:
    glm::dvec3 precise_{0.0, kEyeHeight, 0.0};
    glm::vec3 published_{0.0f, kEyeHeight, 0.0f};
};
