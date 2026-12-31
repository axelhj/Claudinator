                                                                                                
                                                                                             
                                                                                                
                                                                                         
                                                                                
                                                                                                
#pragma once

#include "grid.hpp"
#include "plan.hpp"
#include "mesh.hpp"
#include "scene.hpp"

#include <glm/glm.hpp>

#include <vector>

namespace fire { struct Cell; }
namespace gen {

inline constexpr double kTreePitch = 7.0;                                 

struct SquareLayout {
    double open = 0.0;                                                                 
    double rowX = 0.0;                                       
    std::vector<double> treeY;                       
    struct Bench {
        glm::dvec2 at;               
        double facing;                             
    };
    std::vector<Bench> benches;
    std::vector<glm::dvec2> beds,lamps,pitches;
    double basin=0;
                                                                                            
                                          
    std::vector<glm::dvec2> loops[2];
};
SquareLayout squareLayout(const town::Plot& plot);
                       
inline glm::dvec2 onPlot(const town::Plot& plot, glm::dvec2 q) { return plot.centre + plot.right() * q.x + plot.front * q.y; }

                                                                                                
                                                 
void bench(MeshBuilder& m, glm::vec3 b, glm::vec2 dir, int lod);
                                                                                            
                                                                                       
void addSquares(std::vector<Vertex>& out, const town::Plan& plan, grid::CellCoord cell, int lod, bool collision=false,
                std::vector<glm::vec4>* lamps=nullptr,const fire::Cell* damage=nullptr);

}                  
