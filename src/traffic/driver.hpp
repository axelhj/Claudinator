                                                                                             
                                   
                                                                                       
                                                                         
                                                                                     
                                                                                    
                                          
                                                                                             
                                                                                              
                                                                                          
                                                                                              
                             
                                                          
#pragma once

#include "rng.hpp"
#include "traffic/lanes.hpp"
#include "traffic/passing.hpp"
#include "vehicle.hpp"

#include <glm/glm.hpp>

#include <cstdint>
#include <deque>
#include <optional>

namespace traffic {

enum class DriverState : std::uint8_t { Cruise, Follow, Yield, Crashed, Recover, Rejoin, Chase };

struct Sense {
    glm::vec2 pos{0.0f};                       
    glm::vec2 forward{0.0f, 1.0f};                             
    float speed = 0.0f;                             
    bool upright = true;
    float gap = 1e9f;                                                         
    float gapSpeed = 0.0f;                                                  
    bool junctionHeld = false;                                              
};

class Driver {
public:
    static constexpr float kLateralAccel = 3.0f;                   
    static constexpr float kBrake = 3.5f;                                 
    static constexpr float kCrashTime = 2.5f, kRecoverTime = 1.5f, kStuckTime = 4.0f;
    static constexpr float kChaseSpeed = 26.0f, kChaseLateral = 6.0f;               
    static constexpr double kChaseDirect = 35.0;                           

    Driver(const Lanes& lanes, int lane, double s, float wheelbase, std::uint64_t seed);
    phys::DriveInput update(const Sense& in, float dt);
                                                                              
    void chase(std::optional<glm::dvec2> quarry) { quarry_ = quarry; }
    bool chasing() const { return quarry_.has_value(); }

    DriverState state() const { return state_; }
    int lane() const { return lane_; }
    double along() const { return s_; }
                                                                                           
                                  
    int nextJunction() const;
    double toLaneEnd() const;
                                                                   
    glm::dvec2 ahead(double d);
    void motorwayStyle(bool freight,unsigned style);
    void considerPass(std::span<const Obstacle> obstacles,int self,float dt);
    bool passing() const { return pass_.active(); }
    float targetSpeed() const { return target_; }

private:
    int following(std::size_t k);                                                           
    void track(glm::dvec2 pos);                                              
    float plannedSpeed();
    bool rejoin(glm::dvec2 pos, glm::vec2 forward);                                  
                                                                         
    phys::DriveInput steerAt(glm::dvec2 to, float look, const Sense& in, float v) const;
    void enter(DriverState s) { state_ = s, timer_ = 0.0f; }

    const Lanes* lanes_;
    int lane_;
    double s_;
    float wheelbase_;
    Rng rng_;
    Passing pass_;
    float pace_=1.f;
    bool mayPass_=false;
    std::deque<int> next_;                             
    DriverState state_ = DriverState::Cruise;
    float timer_ = 0.0f, stuck_ = 0.0f, lastSpeed_ = 0.0f, target_ = 0.0f;
    float awaySteer_ = 0.0f;
    std::optional<glm::dvec2> quarry_;
};

}                      
