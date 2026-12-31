                                                                                            
                                               
                                                                                            
                                                                                           
                                                                                     
                                                                                      
                                                                     
                                                                                        
                                                                                                      
                                                                                             
                                                                                          
                                                                                               
                                                                                            
                                                                                               
                                           
                                                                                              
                                                                                              
                                                                                          
                                                                                                
#pragma once

#include "gen/aircraft.hpp"
#include "physics.hpp"
#include "terrain.hpp"

#include <glm/glm.hpp>
#include <algorithm>
#include <array>
#include <optional>
#include <glm/gtc/quaternion.hpp>

namespace fire { class Scene; }

namespace phys {

struct FlightInput {
    float throttle = 0.0f;                                         
    float pitch = 0.0f;                                 
    float roll = 0.0f;                           
    float rudder = 0.0f;                                              
    bool brake = false;                                             
    bool aerobatic = false;                                          
    bool piloted = false;                                                             
};

class Aircraft {
public:
    static constexpr float kCrashStop = 15.0f;                                         
    static constexpr float kCrashSink = 6.0f;                                       
    static constexpr float kCrashScrape = 25.0f;                                               
    static constexpr float kHeliClimb = 8.0f;                                
    static constexpr float kHeliSink = 16.0f;                             
                                                                                                  
    Aircraft(World& world, gen::Craft craft, const terrain::Island& island, glm::dvec3 pos, float yaw);
    ~Aircraft();
    Aircraft(const Aircraft&) = delete;
    Aircraft& operator=(const Aircraft&) = delete;

    void fly(const FlightInput& in, float dt);                                   
    void afterStep(const fire::Scene* trees=nullptr);
    void suspend(bool pause);
    void teleport(glm::dvec3 at);
    void resume(const Aircraft& old);
    void toggleGear();
    bool toggleFlightHold();
    bool toggleHover() { return heli() && toggleFlightHold(); }
    bool flightHold() const { return hold_.active && !crashed_; }

    glm::mat4 body(float alpha) const;                                 
    glm::vec3 position() const { return glm::vec3(cur_.pos); }
    glm::dvec3 precisePosition(float alpha = 1.0f) const { return glm::mix(prev_.pos, cur_.pos, double(alpha)); }
    glm::vec3 velocity() const;
    glm::vec3 forward() const { return cur_.rot * glm::vec3(0.0f, 0.0f, 1.0f); }
    float throttle() const { return throttle_; }                                            
    float power() const { return heli() ? collective_ : throttle_ - reverse_; }
    float gear() const { return gear_; }                         
    bool onGround() const { return wheels_ > 0; }
    bool crashed() const { return crashed_; }
    static constexpr int kBlastJ=25000;
    void hit(int joules) {
        if (joules<=0 || crashed_) return;
        impact_+=std::min(joules,kBlastJ);
        if (impact_>=kBlastJ) crashed_=true;
    }
    float altitude() const { return altitude_; }                               
    bool heli() const { return gen::helicopter(craft_); }
    float propAngle() const { return prop_; }
    glm::dvec3 worldPoint(glm::vec3 local) const { return cur_.pos + glm::dvec3(cur_.rot * local); }
    glm::dvec3 door(glm::vec3 local) const;
    glm::dvec3 door() const { return door(spec_.door); }
    gen::Craft craft() const { return craft_; }
    const gen::CraftSpec& spec() const { return spec_; }
    glm::vec3 rollCentre() const;                                           
    JPH::BodyID id() const { return body_; }
    static constexpr float kFlatRadius = 0.55f;
    int wheelOnRay(glm::vec3 from, glm::vec3 dir, float& distance) const;
    void puncture(int wheel);
    bool flat(int wheel) const { return flat_[std::size_t(wheel)]; }

private:
    struct Pose {
        glm::dvec3 pos{0.0};
        glm::quat rot{1.0f, 0.0f, 0.0f, 0.0f};
    };
    Pose read() const;
    float groundAt(glm::dvec3 p) const;                                                       
    void gearForces();
    void aero();
    void rotorTrees(const fire::Scene& trees);
    void rotor();                        
    void probes();
    World& world_;
    const terrain::Island& island_;
    gen::Craft craft_;
    gen::CraftSpec spec_;
    JPH::BodyID body_;
    Pose prev_, cur_;
    struct Motion { JPH::Vec3 linear, angular; };
    Motion motion() const;
    std::optional<Motion> suspended_;
    glm::vec3 lastVel_{0.0f};
    FlightInput in_;
    float throttle_ = 0.0f, gear_ = 1.0f, prop_ = 0.0f, altitude_ = 0.0f;
    struct Hold {
        bool active = false;
        glm::vec3 velocity{0};
        double height = 0.;
        float heading = 0.f;
    } hold_;
    float collective_ = .5f, reverse_ = 0.0f, rudder_ = 0.0f;
    int wheels_ = 0;
    int impact_=0;
    bool crashed_ = false, gearDown_ = true;
    std::array<bool, gen::kCraftWheels> flat_{};
};

}                   
