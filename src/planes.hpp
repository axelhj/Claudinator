                                                                                          
                                                                                               
                                                                                           
                                                                                                
                                                                                           
                                                                                              
                                                                                            
                                                                                               
                                                                                            
                                      
#pragma once

#include "aircraft.hpp"
#include "camera.hpp"
#include "fx/particles.hpp"
#include "plan.hpp"
#include "vehicle_draw.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <vector>

class Planes {
public:
    static constexpr float kNear = 1500.0f, kFar = 4000.0f, kReach = 6.0f, kLift = 2.5f;
    Planes(phys::World& world, const town::Plan& plan);

                                                                                        
    void update(glm::dvec3 focus, const std::function<bool(glm::dvec2)>& ready);
    void suspend();
                                                                                    
    std::optional<glm::vec3> lift(glm::vec3 feet) const;
    bool enter(glm::dvec3 feet);                                                 
    std::optional<glm::dvec3> leave();                                                         
    void respawn(JPH::BodyID old,gen::Craft type,glm::dvec3 at,float yaw,bool airborne);
    void crossOcean(const Planes& old, glm::dvec3 shift);
    void abandon() { flown_ = -1, input_ = {}; }                                         
    bool flying() const { return flown_ >= 0; }
    phys::Aircraft* flown() { return flown_ >= 0 ? planes_[std::size_t(flown_)].craft.get() : nullptr; }
    const phys::Aircraft* flown() const { return flown_ >= 0 ? planes_[std::size_t(flown_)].craft.get() : nullptr; }
    void setInput(const phys::FlightInput& in) { input_ = in; }
    const phys::Aircraft* runningJet(glm::dvec3 near, double reach) const;
    void toggleGear();
    bool toggleFlightHold() { return flown() && flown()->toggleFlightHold(); }
    void fly(float dt);                                
    void afterStep(const fire::Scene* trees=nullptr);
    struct WheelHit {
        phys::Aircraft* aircraft;
        int wheel;
        float distance;
    };
    std::optional<WheelHit> wheelOnRay(glm::vec3 from, glm::vec3 dir, float distance) const;
                                                                                    
    const phys::Aircraft* hit(JPH::BodyID body, int joules, bool player=false);
    std::vector<const phys::Aircraft*> blast(glm::vec3 at, float radius, JPH::BodyID direct);
    struct Crash { glm::dvec3 at; bool player; };
    std::optional<Crash> takeParkedCrash();
    std::optional<glm::dvec3> takeCrash();
    void fires(std::vector<fx::Source>& out) const;                    
    void draws(float alpha, std::vector<AircraftDraw>& out, bool cockpit = false) const;
    void spectator(float alpha,glm::dvec3 eye,std::vector<AircraftDraw>& out) const;
    void camera(float alpha, glm::vec2 look, float dt, Camera& camera);
    std::size_t count() const { return planes_.size(); }

private:
    struct Slot {
        glm::dvec3 pos{0.0};
        float yaw = 0.0f;
        gen::Craft craft = gen::Craft::Cessna;
        glm::ivec2 cell{0};
        bool rural=false;
    };
    struct Plane {
        std::unique_ptr<phys::Aircraft> craft;
        glm::dvec3 home{0.};
        bool playerCrash = false;
        bool reported = false;              
    };
    phys::World& world_;
    const town::Plan& plan_;
    void beachSlots(glm::dvec3 focus, double radius) const;
    void countrySlots(glm::dvec3 focus,double radius) const;
    mutable std::vector<Slot> slots_;
    mutable glm::ivec2 beachCentre_{0};
    mutable int beachRadius_ = -1;
    std::vector<Plane> planes_;
    int flown_ = -1;
    glm::vec3 boardingDoor_{0.f};
    phys::FlightInput input_;
    float camYaw_ = 0.0f, camPitch_ = 0.0f, lookYaw_ = 0.0f, lookPitch_ = 0.0f;
    float lookHold_ = 0.0f;
    bool camSnap_ = true;
};
