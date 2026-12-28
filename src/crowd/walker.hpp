                                                                                         
                                                              
                                                                              
                                                                  
                                                                                            
                                                                                               
                                                
                                                                                        
                                                           
                                                                                              
                                                                                          
                                                                                           
                 
#pragma once

#include "anim/animator.hpp"
#include "rng.hpp"
#include "traffic/lanes.hpp"
#include "traffic/obstacle.hpp"

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <vector>

namespace crowd {

enum class WalkerState : std::uint8_t { Walk, Wait, Dodge, Flee, Down, GetUp, CarryOn, Pursue };

struct Threats {
    const std::vector<traffic::Obstacle>* cars = nullptr;                    
    glm::vec2 player{1e9f};
    glm::vec2 aim{0.0f};                                                           
    glm::vec2 pursuit{1e9f};
    float pursuitStop = 0.0f;
    glm::vec2 alarm{1e9f};                                                
    float y = 0.0f;                                                                         
    std::function<bool(glm::vec2)> blocked;
    std::function<bool(glm::vec2, glm::vec2)> obstructed;
    bool clear(glm::vec2 from, glm::vec2 to) const {
        if (from == to) return true;
        if (obstructed && obstructed(from, to)) return false;
        if (!blocked) return true;
        const int steps = std::max(1, int(std::ceil(glm::distance(from, to) / .1f)));
        for (int i = 1; i <= steps; ++i)
            if (blocked(glm::mix(from, to, float(i) / float(steps)))) return false;
        return true;
    }
};

class Walker {
public:
    static constexpr float kPatience = 12.0f, kFleeTime = 4.0f, kDownTime = 3.0f, kGetUpTime = 1.4f;
    static constexpr float kGetUpFrontTime = 2.0f;
    static constexpr float kRunSpeed = 4.2f;

    Walker(const traffic::Lanes& walks, int lane, double s, std::uint64_t seed);
    void update(const Threats& t, float dt);
    bool impact(const Threats& t);
    void fleeFrom(glm::vec2 threat);
                                                      
    void keepOutOfCars(const Threats& t);
                                                                                     
    void knock(glm::vec2 vel);
                                                           
    void lie(glm::vec2 pos);
                                                                      
    void standUp(glm::vec2 pos, float yaw, bool front);
                                                                                 
    void stepOut(glm::vec2 pos, float yaw);
                                                                               
    void shove(glm::vec2 d);
    bool down() const { return state_ == WalkerState::Down || state_ == WalkerState::GetUp; }

    WalkerState state() const { return state_; }
    glm::vec2 pos() const { return pos_; }
    int lane() const { return lane_; }
    float yaw() const { return yaw_; }                                            
    glm::vec2 velocity() const { return vel_; }
    bool knockedThisFrame() const { return knocked_; }
    anim::MotionInput motion() const;

private:
    void walk(const Threats& t, float dt);
    void turnAround(glm::vec2 forward);
    void follow(const Threats& t, const traffic::Lane& lane, float step);
    void moveFree(glm::vec2 dir, float speed, const Threats& t, float dt);
                                                      
    bool carComing(glm::vec2 a, glm::vec2 b, float seconds, const Threats& t) const;
                                                                                                           
    bool inPath(const Threats& t, float minSpeed, float margin, float seconds, glm::vec2* from = nullptr) const;
    const traffic::Obstacle* hitBy(const Threats& t) const;
    glm::vec2 graphPos() const;
    void enter(WalkerState s) { state_ = s, timer_ = 0.0f; }

    const traffic::Lanes* walks_;
    int lane_, choice_ = -1;                                                  
    double s_;
    Rng rng_;
    float pace_, side_;                                              
    WalkerState state_ = WalkerState::Walk;
    float timer_ = 0.0f, dodge_ = 0.0f;
    glm::vec2 pos_{0.0f}, vel_{0.0f}, away_{0.0f}, offset_{0.0f};
    glm::vec2 shove_{}, detour_{}, freeSide_{};
    bool reversing_ = false, sidestepping_ = false;
    float holdSide_ = 0.f;
    float yaw_ = 0.0f;
    bool knocked_ = false, front_ = false;
};

}                    
