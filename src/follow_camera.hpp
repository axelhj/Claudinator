                                                                                                
                                                                                                
                                                                                             
                                                                                           
                                                                                           
                                                         
                                                                                   
#pragma once

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <functional>
#include <numbers>

struct FollowCamera {
    static constexpr float kDistance = 4.5f;                           
    static constexpr float kFocusHeight = 1.6f;                      
    static constexpr float kLead = 0.35f;                                                       
    static constexpr float kMaxLead = 2.0f;                    
    static constexpr float kFocusRate = 5.0f;                                          
    static constexpr float kPitch = -0.22f;                                            
    static constexpr float kMinPitch = -1.2f, kMaxPitch = 0.7f;
    static constexpr float kSwingDelay = 0.8f;                                  
    static constexpr float kSwingRate = 1.6f;                        
    static constexpr float kIdleDelay = 3.0f;                                           
    static constexpr float kRecentreRate = 0.8f;        
    static constexpr float kPullOutRate = 1.2f;                               
    static constexpr float kRadius = 0.25f;                          
    static constexpr float kSensitivity = 0.0025f;                        
    static constexpr float kAimDistance = 2.4f, kAimShoulder = 1.0f, kAimRate = 10.0f;

                                                                                           
    using Cast = std::function<float(glm::vec3 from, glm::vec3 dir, float maxDist)>;

    float yaw = 0.0f, pitch = kPitch;
    float range = kDistance, height = kFocusHeight;                                
    float distance = kDistance;                             
    glm::vec3 focus{0.0f};
    float sinceLook = 1e3f, still = 0.0f;            
    bool placed = false;
    bool aiming = false;                        
    bool manual = false;                                                                             
    float maxPitch = kMaxPitch;                                                     
    float aim = 0.0f;                                     

    glm::vec3 forward() const {
        return {std::cos(pitch) * std::sin(yaw), std::sin(pitch), -std::cos(pitch) * std::cos(yaw)};
    }
    glm::vec3 eye() const { return focus - forward() * distance; }

    static float wrap(float a) {
        constexpr float pi = std::numbers::pi_v<float>;
        return a - 2.0f * pi * std::floor((a + pi) / (2.0f * pi));
    }
    static float ease(float rate, float dt) { return 1.0f - std::exp(-rate * dt); }

                                                                                       
    void snap(glm::vec3 feet, float facingYaw) {
        yaw = facingYaw;
        pitch = kPitch;
        focus = feet + glm::vec3(0.0f, height, 0.0f);
        distance = range;
        placed = true;
    }

                                                                                       
    void update(glm::vec3 feet, glm::vec3 velocity, float facingYaw, glm::vec2 look, float dt,
                const Cast& cast) {
        if (!placed) snap(feet, facingYaw);
        if (look != glm::vec2(0.0f)) {
            yaw = wrap(yaw + look.x * kSensitivity);
            pitch = std::clamp(pitch - look.y * kSensitivity, kMinPitch, maxPitch);
            sinceLook = 0.0f;
        } else {
            sinceLook += dt;
        }
        const glm::vec3 flat(velocity.x, 0.0f, velocity.z);
        const float speed = glm::length(flat);
        still = speed < 0.3f ? still + dt : 0.0f;

        aim += ((aiming ? 1.0f : 0.0f) - aim) * ease(kAimRate, dt);
        const bool settle = !aiming && !manual && sinceLook > kSwingDelay;                              
        if (settle && speed > 1.0f) {
                                                                                           
            const float d = wrap(std::atan2(flat.x, -flat.z) - yaw);
            const float weight = 1.0f - std::clamp((std::abs(d) - 1.8f) / 0.6f, 0.0f, 1.0f);
            const float rate = kSwingRate * std::min(speed / 5.0f, 1.5f) * weight;
            yaw = wrap(yaw + d * ease(rate, dt));
            pitch += (kPitch - pitch) * ease(rate * 0.5f, dt);
        } else if (settle && still > kIdleDelay) {
            yaw = wrap(yaw + wrap(facingYaw - yaw) * ease(kRecentreRate, dt));
            pitch += (kPitch - pitch) * ease(kRecentreRate, dt);
        }

        pitch = std::min(pitch, maxPitch);
        const glm::vec3 right(std::cos(yaw), 0.0f, std::sin(yaw));
                                                                                             
                                                                                                 
        glm::vec3 lead = flat * kLead;
        if (glm::length(lead) > kMaxLead) lead *= kMaxLead / glm::length(lead);
        const glm::vec3 target = feet + glm::vec3(0.0f, height, 0.0f) + lead + right * (kAimShoulder * aim);
        focus += velocity * dt;
        focus += (target - focus) * ease(kFocusRate + 10.0f * aim, dt);

        const float reach = range + (kAimDistance - range) * aim;
        const float free = cast ? cast(focus, -forward(), reach) : reach;
        if (free < distance) distance = free;                    
        else distance += (free - distance) * ease(kPullOutRate, dt);
        // The swept sphere already includes the near plane. A minimum arm
        // length would push the eye past very close hits on slopes and walls.
        distance = std::max(distance, 0.f);
    }
};
