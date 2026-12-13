                                                                                           
                                                                                          
                                                                                              
                                                          
#pragma once

#include "mesh.hpp"
#include "rng.hpp"

#include <cstdint>
#include <vector>

namespace gen {

enum class WindowKind : std::uint8_t {
    Punched,                                        
    Sash,                                                                              
    Casement,                                                              
    Arched,                                                  
    Ribbon,                                                                  
    CurtainWall,                                                                
    Storefront,                                                                
    RollUp,                                                      
    Dormer,                                                                   
    Bay,                                                                     
    Count
};
inline constexpr int kWindowKinds = static_cast<int>(WindowKind::Count);
const char* windowKindName(WindowKind k);

                                                                            
enum class Glass : std::uint8_t { Home, Office, Shop, Curtain };

struct WindowSpec {
    WindowKind kind = WindowKind::Punched;
    float width = 1.2f, height = 1.6f;                                                  
    float sill = 0.9f;                                                          
    float depth = 0.12f;                                                      
    float frame = 0.06f;                                  
    int cols = 1, rows = 1;                                        
    bool arch = false;                                                      
    bool shutters = false, lintel = false, sillTrim = false;
    bool door = false;                                                                     
    Surface frameSurface{Material::TrimPaint, {0.92f, 0.92f, 0.9f}};
    Surface trimSurface{Material::TrimPaint, {0.92f, 0.92f, 0.9f}};                           
    glm::vec3 shutterTint{0.12f, 0.22f, 0.16f};
    glm::vec3 glassTint{1.0f};
    Glass glass = Glass::Home;
};

                                                                              
WindowSpec defaultWindow(WindowKind k);
WindowSpec randomWindow(Rng& r, WindowKind k);
                                                                                       
WindowSpec defaultDoor();

                                                         
                                                                                               
                                                                                             
                                        
                                                        
inline constexpr std::uint32_t kWindowStrip = 0x40000000u;
std::uint32_t windowId(std::uint64_t seed, Glass g);

                                                                                           
                                                                                           
Rect openingIn(Rect cell, const WindowSpec& spec);

                                                                                               
                                                                                               
                                                                                       
void addWindowModule(MeshBuilder& m, const Frame& f, Rect cell, const WindowSpec& spec,
                     const Surface& wall, std::uint32_t id, int lod);

                                                                                           
                                                                                   
void addBay(MeshBuilder& m, const Frame& f, Rect cell, const WindowSpec& spec,
            const Surface& wall, const Surface& roof, std::uint32_t id, int lod);

                                                                                       
                                                                            
void addDormer(MeshBuilder& m, const Frame& f, float centre, float base, float back,
               const WindowSpec& spec, const Surface& wall, const Surface& roof,
               std::uint32_t id, int lod);

                                                                                     
void buildWindowShowcase(std::vector<Vertex>& out, float zWall);

}                  
