                                                                                                 
                                                                                          
                                                                                             
                                                                                        
                                                                                           
                                                                                              
              
                                                                                
                                                                                   
#pragma once

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <functional>
#include <optional>

struct CarCamera {
    enum class View { Roadside, FirstPerson, Behind, Side, BehindFar };
    static constexpr float kBikeFov = glm::radians(80.f);
    static constexpr float kNearRange = 7.5f, kFarRange = 12.5f;
    bool behind() const { return view == View::Behind || view == View::BehindFar; }
    float range() const { return view == View::BehindFar ? kFarRange : kNearRange; }

    void press(View requested, bool driving) {
        select(driving && requested == View::Behind && view == View::Behind ? View::BehindFar : requested);
    }
    static constexpr float kAhead = 14.0f, kAheadPerSpeed = 1.6f;                                           
    static constexpr float kAside = 7.0f, kHeight = 1.4f;                                    
    static constexpr float kPast = 35.0f, kLost = 80.0f;                                     
    static constexpr float kSensitivity = 0.0025f, kMaxLookYaw = glm::radians(180.f), kMaxLookPitch = 0.8f;
    static constexpr float kLookBack = 2.0f;                                                        

                                                                
    using Cast = std::function<float(glm::vec3 from, glm::vec3 dir, float maxDist)>;

    View view = View::Behind;
    glm::vec3 pos{0.0f};
    float yaw = 0.0f, pitch = 0.0f;
    std::optional<glm::vec3> roadside;                      
    float lookYaw = 0.0f, lookPitch = 0.0f, sinceLook = 0.0f;

    void select(View v) {
        view = v;
        roadside.reset();
        lookYaw = lookPitch = sinceLook = 0.0f;
    }

                                                                                               
                                                                                         
                                                      
    void update(const glm::mat4& body, glm::vec3 half, glm::vec3 velocity, glm::vec2 look, float dt, const Cast& cast,
                std::optional<glm::vec3> eye = std::nullopt, bool bike = false,
                glm::vec3 riderOffset = {}) {
        const glm::vec3 at(body[3]), right(body[0]), up(body[1]), ahead(body[2]);
        switch (view) {
            case View::BehindFar:
            case View::Behind: return;
            case View::FirstPerson: {
                if (look != glm::vec2(0.0f)) {
                    lookYaw = std::clamp(lookYaw + look.x * kSensitivity, -kMaxLookYaw, kMaxLookYaw);
                    lookPitch = std::clamp(lookPitch - look.y * kSensitivity, -kMaxLookPitch, kMaxLookPitch);
                    sinceLook = 0.0f;
                } else if ((sinceLook += dt) > 1.0f) {
                    const float k = std::exp(-kLookBack * dt);
                    lookYaw *= k, lookPitch *= k;
                }
                if (bike) {
                    // Follow the visor, easing head travel at full bank to keep
                    // the downhill grip in frame. Only mouse look tilts the gaze.
                    const float bank=glm::smoothstep(.08f,.68f,std::abs(right.y));
                    const glm::vec3 visor(0,1.46f-.08f*bank,-.62f);
                    pos=glm::vec3(body*glm::vec4(visor+riderOffset*(1.f-.5f*bank),1));
                    const auto heading=std::abs(ahead.y)<.999f ? ahead : glm::cross(right,glm::vec3(0,1,0));
                    yaw=std::atan2(heading.x,-heading.z)+lookYaw;
                    pitch=lookPitch;
                    return;
                }
                pos = eye ? glm::vec3(body * glm::vec4(*eye, 1.0f))
                          : at + right * (half.x * 0.35f) + up * (half.y * 1.5f) + ahead * (half.z * 0.05f);
                                                                                                     
                const glm::vec3 flat = ahead * std::cos(lookYaw) - right * std::sin(lookYaw);
                aim(flat * std::cos(lookPitch) + up * std::sin(lookPitch));
                return;
            }
            case View::Side:
                pos = at + right * (half.x + 1.4f) + up * (half.y * 1.1f) - ahead * (half.z * 0.4f);
                aim(ahead - right * 0.1f - up * 0.06f);
                return;
            case View::Roadside: {
                const bool past = roadside && glm::dot(at - *roadside, roadsideHeading_) > kPast;
                if (!roadside || past || glm::distance(*roadside, at) > kLost) {
                    glm::vec3 way(velocity.x, 0.0f, velocity.z);
                    const float speed = glm::length(way);
                    const glm::vec3 vertical(0.0f, 1.0f, 0.0f);
                    if (speed <= 2.0f) {
                        way = glm::vec3(ahead.x, 0.0f, ahead.z);
                        if (glm::dot(way, way) < 0.01f) way = glm::cross(right, vertical);
                    }
                    way = glm::normalize(way);
                    roadsideHeading_ = way;
                    const glm::vec3 side = glm::cross(way, vertical);
                    const glm::vec3 from = at + glm::vec3(0.0f, kHeight, 0.0f);
                    const glm::vec3 want = from + way * (kAhead + kAheadPerSpeed * speed) + side * kAside;
                    const float len = glm::length(want - from);
                    const glm::vec3 dir = (want - from) / len;
                    const float free = cast ? cast(from, dir, len) : len;
                    roadside = from + dir * std::max(free - 0.3f, 0.0f);
                }
                pos = *roadside;
                aim(at + up * 0.8f - pos);
                return;
            }
        }
    }

    void updateFlyBy(const glm::mat4& body, float halfSpan, glm::vec3 velocity, float dt, const Cast& cast) {
        const glm::vec3 target = glm::vec3(body[3]) + glm::vec3(body[1]) * 1.8f;
        if (!roadside) {
            const float speed = glm::length(velocity);
            const glm::vec3 heading = speed > 2.0f ? velocity / speed : glm::vec3(body[2]);
            const glm::vec3 vertical(0.0f, 1.0f, 0.0f);
            glm::vec3 side = glm::cross(heading, vertical);
            side = glm::dot(side, side) > 0.01f ? glm::normalize(side) : glm::vec3(body[0]);
            const float lead = std::clamp(speed * 2.8f, 35.0f, 1050.0f);
            const glm::vec3 offset = heading * lead + side * (halfSpan + std::clamp(speed * .12f, 9.0f, 30.0f))
                + vertical * std::clamp(speed * .06f, 3.0f, 15.0f);
            const float distance = glm::length(offset);
            const float clear = cast ? cast(target, offset / distance, distance) : distance;
            roadside = target + offset * (std::min(distance, std::max(clear - .4f, 1.0f)) / distance);
            flyByDrift_ = velocity * .12f;
        } else {
            *roadside += flyByDrift_ * dt;
        }
        pos = *roadside;
        aim(target - pos);
    }

private:
    glm::vec3 flyByDrift_{0.0f};
    glm::vec3 roadsideHeading_{0.0f};

    void aim(glm::vec3 dir) {
        if (glm::dot(dir, dir) < 1e-8f) return;
        dir = glm::normalize(dir);
        yaw = std::atan2(dir.x, -dir.z);
        pitch = std::asin(std::clamp(dir.y, -1.0f, 1.0f));
    }
};
