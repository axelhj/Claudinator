                                                                                              
                                                                                               
                                                                                         
                                                                                           
                                                                               
                                                                 
#pragma once

#include "scene.hpp"

#include <glm/glm.hpp>

#include <cstdint>
#include <vector>

namespace gen {

enum class Craft : std::uint8_t { Cessna, Jet, Fighter, Heli, AttackHeli, Ultralight, Widebody, PoliceHeli, Bomber, Count };
constexpr bool jet(Craft c) { return c == Craft::Jet || c == Craft::Widebody || c == Craft::Fighter; }
inline constexpr float kRotorRadius=5.f, kBomberEngine=3.65f;
inline constexpr float kWidebodyDoors[] = {20.f, 9.f, -10.f, -18.f};
constexpr bool propPlane(Craft c) { return c == Craft::Cessna || c == Craft::Ultralight || c == Craft::Bomber; }
constexpr bool helicopter(Craft c) { return c == Craft::Heli || c == Craft::AttackHeli || c == Craft::PoliceHeli; }
constexpr bool hasParachute(Craft c) { return c!=Craft::Widebody && c!=Craft::Count; }
constexpr bool armed(Craft c) { return c == Craft::Fighter || c == Craft::AttackHeli || c == Craft::Bomber; }

struct CraftSpec {
    float mass = 1100.0f;                      
    float vMax = 97.0f, vTakeoff = 69.0f;                                                  
    float accel = 7.0f;                                                    
    float rollRate = 2.2f, pitchRate = 0.9f, yawRate = 0.5f;                           
    glm::vec3 nose{0.0f}, mainL{0.0f};                                                            
    float strut = 0.6f, wheelR = 0.3f;                                      
    glm::vec3 hullCentre{0.0f}, hullHalf{0.5f};                                            
    glm::vec3 wingCentre{0.0f}, wingHalf{0.5f};
    glm::vec3 prop{0.0f};                                                             
    glm::vec3 door{0.0f};                                                                              
    glm::vec3 eye{0.0f};                                                                   
    bool bogies = false;
    std::vector<glm::vec3> probes;                                                             
    glm::vec3 gearPivot() const { return {0.0f, hullCentre.y, mainL.z}; }
};
CraftSpec craftSpec(Craft c);

inline constexpr int kCraftWheels = 3;
struct CraftWheel {
    glm::vec3 contact;
    float radius, halfWidth;
    int tyres = 1;
    glm::vec3 axle() const { return contact + glm::vec3(0, radius, 0); }
    glm::vec3 centre(int tyre, float compression = 1.f) const {
        const float side = tyres == 1 ? 0.f : tyre%2 ? 1.f : -1.f;
        const int row = tyre/2 - tyres/4;
        return axle()+glm::vec3(side*halfWidth*1.35f, 0.f, row*radius*2.35f*compression);
    }
};
CraftWheel craftWheel(const CraftSpec& spec, int index);
std::vector<Vertex> craftTyre(const CraftWheel& wheel);
std::vector<Vertex> craftBody(Craft c, bool detailed = false);
std::vector<Vertex> craftProp(Craft c);                  
std::vector<Vertex> craftGear(Craft c);

}                  
