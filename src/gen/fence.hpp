                                                                                               
                                                                                        
                                                                                             
                                                                                             
                                                                                             
                                                                                         
                 
#pragma once

#include "mesh.hpp"

#include <glm/glm.hpp>

#include <cstdint>
#include <functional>
#include <vector>

namespace fire { struct Cell; }

namespace gen {

enum class FenceStyle : std::uint8_t {
    Picket, Board, ChainLink, Iron, Hedge, BrickWall, PostRail, DryStone, Count
};
                                                                                                   
inline bool flammable(FenceStyle style) {
    return style==FenceStyle::Hedge || style==FenceStyle::Picket ||
           style==FenceStyle::Board || style==FenceStyle::PostRail;
}
enum class FencePattern : std::uint32_t { Solid, Picket, Board, ChainLink, Iron, Rails };
                                                                         
std::uint32_t fenceId(FencePattern p, float height);

struct FenceSpec {
    FenceStyle style = FenceStyle::Picket;
    float height = 1.0f;
    glm::vec3 color{0.92f};
    float missing = 0.0f;                                  
    float lean = 0.0f;                                        
    bool barbed = false;                                                     
    std::uint64_t seed = 0;
};

                                             
using GroundFn = std::function<float(glm::vec2)>;

                                                                                               
                                                        
struct FencePanel {
    glm::vec3 a{0.0f}, b{0.0f};                                                    
    float height = 1.0f;
    float width = 0.06f;                                           
    bool solid = false;                           
    std::uint32_t windowId = 0;                              
    glm::vec3 color{1.0f};
    FenceStyle style=FenceStyle::Picket;
    glm::vec2 midpoint() const { return {.5f*(a.x+b.x),.5f*(a.z+b.z)}; }
};
                                                                                    
std::vector<Vertex> fencePanelMesh(float length, float height, std::uint32_t windowId, glm::vec3 color);

                                                                                   
void fenceRun(MeshBuilder& m, const std::vector<glm::vec2>& pts, const FenceSpec& spec,
              const GroundFn& ground, int lod, std::vector<FencePanel>* panels = nullptr,
              const fire::Cell* damage = nullptr);

}                  
