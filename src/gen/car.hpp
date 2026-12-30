                                                                                        
                                                                                             
                             
                                                                                          
                                                                                         
                                                                                          
                                                                                             
                                                                                              
        
#pragma once

#include "gen/plants.hpp"

#include <glm/glm.hpp>

#include <array>
#include <vector>

namespace gen {

inline constexpr int kBikeDetailLod = -1;
inline constexpr float kBikeDetailRange = 7.f;
inline bool isBike(Model m) { return m == Model::CafeBike || m == Model::CruiserBike || m == Model::SuperBike; }
inline bool isCart(Model m) { return m==Model::GoKart || m==Model::GolfCart; }
inline bool isFormula(Model m) { return m>=Model::FormulaRed && m<=Model::FormulaBlue; }
inline bool openSeat(Model m) { return isCart(m) || isFormula(m); }
inline bool isSaetta(Model m) { return m==Model::Saetta || m==Model::SaettaSport; }
inline bool isCar(Model m) { return (m >= Model::Sedan && m <= Model::Saetta) || m == Model::Semi || m == Model::Roadster || m == Model::SaettaSport || isBike(m) || openSeat(m); }
inline constexpr glm::vec3 kTaxiPaint{0.9f, 0.55f, 0.02f};           
std::vector<Vertex> carMesh(Model m, int lod);
                                                                                      
glm::vec3 carHalfExtents(Model m);
float carInertiaHeight(Model m);

                                                                                  
struct CarSpec {
    float length, width, wheelR, wheelbase, track, wheelHalfWidth, mass;
    glm::vec3 half;                   
    float torqueNm = 220.0f, maxRpm = 6500.0f, dragArea = .72f, rolling = .012f;
    bool broadTorque = false;
    Model model = Model::Sedan;
};
// Both factory red finishes identify the higher-output café bike.
inline constexpr glm::vec3 kScarlet{.82f,.028f,.014f}, kCrimson{.64f,.016f,.008f};
CarSpec carSpec(Model m, glm::vec3 paint = {});
std::array<std::vector<glm::vec3>, 3> carCollisionHull(Model m, float bottom);
                                                                                            
                                                                                            
                                                                                       
                                                                                           
                                         
struct CarParts {
    std::vector<Vertex> body, doors[2], steering;                                 
};
CarParts carParts(Model m, bool interior, bool detailed = false);
                                                                        
glm::vec3 carEye(Model m);
                                                                                         
                                                                                         
                        
struct CarCabin {
    glm::vec3 seat, hinge;
    float doorBack, headroom;
    float floor = 0.f;
};
CarCabin carCabin(Model m);
inline constexpr float kDoorOpen = 1.1f;                            
inline constexpr float kSteeringRim = 0.19f;
inline float steeringRim(Model m) { return isFormula(m) ? .145f : m==Model::GoKart ? .135f : m==Model::GolfCart ? .162f : kSteeringRim; }
inline constexpr float kWheelLock = 2.4f;                                              
                                                                                   
glm::mat4 carSteeringFrame(Model m, float steer);
                                                                                              
glm::mat4 carDoorFrame(Model m, int side, float open);
std::vector<Vertex> carWheel(Model m);

}                  
