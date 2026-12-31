                                                                                           
                                                                                              
                                                                                              
                                                                         
                                                                                              
                                                                                     
                                                                                 
                                                                                            
#pragma once

#include "gen/windows.hpp"
#include "gen/street_level.hpp"
#include "mesh.hpp"
#include "rng.hpp"

#include <cstdint>
#include <string>

namespace gen {

struct FacadeSpec {
    int floors = 3;                                   
    float groundHeight = 3.8f, floorHeight = 3.3f;
    float bay = 3.0f;                                                               
    float corner = 0.0f;                                          
    WindowSpec a, b;
    std::uint32_t rhythm = 0;                                               
    int rhythmLength = 1;
    bool symmetric = true;                              
    int swapEvery = 0;                                                         
    bool groundOwn = false;                                                         
    WindowSpec ground;
    bool door = false;                                                            
    WindowSpec doorSpec = defaultDoor();
    bool topOwn = false;                                                   
    WindowSpec top;
    int detailFloors = 1000;                                                          
    Surface wall{Material::Brick}, groundWall{Material::Brick};
    std::uint64_t seed = 0;               
    bool frenchBalconies = false, windowGardens = true;
    StreetLevel street=StreetLevel::Housing;
    std::uint8_t alleyWalls=0; // Plain service faces in very narrow gaps.
};

float facadeHeight(const FacadeSpec& s);
                                                                
void randomRhythm(Rng& r, FacadeSpec& s);
std::string rhythmString(const FacadeSpec& s);
                                                                                          
const WindowSpec& windowAt(const FacadeSpec& s, int floor, int bay, int bays, bool front);

                                                                                             
                                      
void buildFacade(MeshBuilder& m, const Wall& wall, const FacadeSpec& s, int face, int lod);

                                                                                             
                                                      
std::uint32_t paintedFacadeId(float bay, float floorHeight, const WindowSpec& w, unsigned variant);


}                  
