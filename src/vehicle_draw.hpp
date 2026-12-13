                                                                                          
                                                                               
#pragma once

#include "gen/aircraft.hpp"
#include "gen/boat.hpp"
#include "gen/plants.hpp"
#include "gen/train.hpp"

#include <glm/glm.hpp>

#include <array>

struct VehicleDraw {
    gen::Model model = gen::Model::Sedan;
    glm::vec3 paint{1.0f};
    bool burnt = false;                                       
    glm::dvec3 origin{0.0};          
                                                                                        
                                                                                   
                                                                                             
                                                                                              
                                                               
    std::array<glm::mat4, 5> joints{};
                                                                                              
                                                                                      
    float steer = 0.0f;
    std::array<float, 2> doors{};
};

inline void setFlat(glm::mat4& wheel, float sag, float rolling) {
    wheel[0][3] = sag;
    wheel[1][3] = rolling;
}

                                                                           
inline glm::mat4 movedJoint(glm::mat4 m, glm::vec3 t) {
    const glm::vec4 data(m[0][3], m[1][3], m[2][3], m[3][3]);
    m[0][3] = m[1][3] = m[2][3] = 0.0f, m[3][3] = 1.0f;
    m[3] += glm::vec4(t, 0.0f);
    m[0][3] = data.x, m[1][3] = data.y, m[2][3] = data.z, m[3][3] = data.w;
    return m;
}

                                                                                              
                                    
struct AircraftDraw {
    gen::Craft craft = gen::Craft::Cessna;
    bool burnt = false;
    glm::dvec3 origin{0.0};
    std::array<glm::mat4, 3 + gen::kCraftWheels> joints{};
};

                                                                                               
struct TrainDraw {
    glm::dvec3 origin{0.0};
    std::array<glm::mat4, gen::kTrainCars> joints{};
};

struct BoatDraw {
    gen::BoatKind kind = gen::BoatKind::Motor;
    std::uint64_t seed = 0;
    glm::dvec3 origin{0.0};
    glm::mat4 rotation{1.0f};
    float sailAngle = 0.0f;
};

inline constexpr std::size_t kWakeSamples = 16;

struct BoatWake {
    glm::dvec2 position;
    glm::vec2 forward;
    float seconds, strength;
};
