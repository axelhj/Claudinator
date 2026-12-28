                                                                                          
                                                                                        
#pragma once

#include "gen/car.hpp"
#include "mesh.hpp"

namespace gen::car_detail {

struct Shape {
    float length, width;
    float wheelR, wheelbase;                                                         
    float sill;                                      
    float nose, belt, tail;                                                                     
                                                                                               
    float wsBase, roofFront, roofRear, blBase;
    float roof;
    float tumble = 0.12f;                                                            
    float endRound = 0.38f;                                         
    bool midEngine = false;
    bool rearGlass = true;
    bool tractor = false;
    bool openTop = false;
                                                                                                
    float boxFrom = 0.0f, boxTo = 0.0f, boxBottom = 0.0f, boxTop = 0.0f, boxWiden = 0.0f;
    bool box() const { return boxTo > boxFrom; }
};
Shape shapeOf(Model m);
std::vector<Vertex> preview(Model model, int option);

inline const Surface kPaint{Material::CarPaint}, kGlass{Material::Glass, {0.5f, 0.55f, 0.6f}};
                                                                 
inline const Surface kClearGlass{Material::CarGlass, {0.5f, 0.55f, 0.6f}};
inline const Surface kRubber{Material::Rubber}, kMetal{Material::Aluminum};
inline constexpr float kInset = 0.12f;                                                             

                                                                                                   
struct Section {
    float under, top, roof, halfWidth;
};
Section sectionAt(const Shape& s, float z);

                                                                                              
                                                                          
struct Lining {
    float from, to;
    Surface door, head;
};

                                                                                           
struct DoorSpan {
    float from, to;
};
DoorSpan doorSpan(const Shape& s);
                                                                                              
                                                                           
struct DoorSplit {
    std::vector<Vertex>* out[2];
};

                                                                                            
                                                                                               
                                                                                         
           
void loftBody(MeshBuilder& m, const Shape& s, int lod, Surface paint, Surface glass, const Lining* lining = nullptr,
              const DoorSplit* doors = nullptr);

                                                                                             
struct Cabin {
    float floor;                         
    float seatTop;                               
    float dash;                                        
    float frontBack;                                    
    float recline; // horizontal travel per metre up the front seat back
    float seatX;                                       
    bool rear;                                                                 
    float rearFront, rearBack;                                                         
    float liningFrom;                                                         
    glm::vec3 wheel;                                 
};
Cabin cabinOf(const Shape& s);
inline constexpr float kWheelTilt = 0.42f;                                                
                                                                                             
                                                            
void addInterior(MeshBuilder& m, const Shape& s, Model model, bool wheel, bool detailed);
                                                                                     
void addSteeringWheel(MeshBuilder& m, bool detailed = false);

}                              
