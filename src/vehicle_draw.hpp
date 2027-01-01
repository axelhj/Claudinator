                                                                                          
                                                                               
#pragma once

#include "gen/aircraft.hpp"
#include "gen/boat.hpp"
#include "gen/plants.hpp"
#include "gen/train.hpp"

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <array>

struct VehicleDraw {
    gen::Model model = gen::Model::Sedan;
    glm::vec3 paint{1.0f};
    bool burnt = false;                                       
    glm::dvec3 origin{0.0};          
                                                                                        
                                                                                   
                                                                                             
                                                                                              
                                                               
    std::array<glm::mat4, 5> joints{};
                                                                                              
                                                                                      
    glm::vec2 sway{0.0f};
    float steer = 0.0f;
    std::array<float, 2> doors{};
    bool cockpit = false;
    bool rider = false;
    glm::vec2 riderShift{0.f};
    float speedKph = 0.f;
    bool patrol=false;
    int flash=-1;
    float liftAngle=0.f;
    float burnAge=-1.f; // Seconds since burnout, negative for intact or untracked vehicles.
};

inline glm::mat4 sprungBody(const glm::mat4& body, glm::vec2 sway) {
    return glm::rotate(glm::rotate(body, sway.x, glm::vec3(1, 0, 0)), sway.y, glm::vec3(0, 0, 1));
}

inline void setFlat(glm::mat4& wheel, float sag, float rolling) {
    wheel[0][3] = sag;
    wheel[1][3] = rolling;
}

                                                                           
inline glm::mat4 wheelTransform(glm::mat4 wheel) {
    const float sag = wheel[0][3], radius = wheel[1][3];
    if (sag <= 0.f) return wheel;
    wheel[0][3] = wheel[1][3] = 0.f;
    // Compress along world up so the flat never rotates around the axle.
    for (int i=0; i<3; ++i) wheel[i].y *= radius/(radius+sag);
    return wheel;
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
    bool cockpit = false;
};

                                                                                               
struct TrainDraw {
    glm::dvec3 origin{0.0};
    std::array<glm::mat4, gen::kTrainCars> joints{};
    std::array<bool,gen::kTrainCars> underground{};
    bool local=false;
    bool cockpit = false;
};

struct BoatDraw {
    gen::BoatKind kind = gen::BoatKind::Motor;
    std::uint64_t seed = 0;
    glm::dvec3 origin{0.0};
    glm::mat4 rotation{1.0f};
    float sailAngle = 0.0f;
    bool cockpit = false;
    bool crew = false;
};

inline constexpr std::size_t kWakeSamples = 16;

struct BoatWake {
    glm::dvec2 position;
    glm::vec2 forward;
    float seconds, strength;
};
