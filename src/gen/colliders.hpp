                                                                                             
                                                                                                
                                                                                              
                                                                                           
                                                                                              
                                                                                                  
                                                                                              
                                
#pragma once
#include "damage.hpp"

#include "gen/fence.hpp"
#include "gen/plants.hpp"
#include "gen/placement.hpp"
#include "grid.hpp"
#include "plan.hpp"

#include <glm/glm.hpp>

#include <vector>

namespace gen {

struct ColliderBox {
    glm::vec3 centre{0.0f};                              
    glm::vec3 half{0.0f};                                              
    glm::vec2 forward{0.0f, 1.0f};                                        
};

struct ColliderPost {
    glm::vec3 base{0.0f};                           
    float radius = 0.3f, height = 3.0f;
};

struct CellColliders {
    grid::CellCoord cell;
    std::vector<glm::vec3> triangles;                                              
    std::vector<ColliderBox> boxes;

    std::vector<std::pair<std::size_t,std::size_t>> towerSections;
    std::vector<Placement> buildings;                                                   
    std::vector<Plant> cars;                       
    std::vector<fire::Trunk> trees;
    std::vector<std::pair<std::size_t,std::size_t>> extras;
    std::vector<ColliderPost> posts;            
    std::vector<ColliderPost> bushes;                                  
    std::vector<FencePanel> hedges;
    std::vector<FencePanel> panels;                                                             
};

                                                                                        
bool plantPost(Model m, float& radius, float& height);
std::vector<fire::Trunk> treeTrunks(const Instances& plants);
std::vector<fire::Trunk> fireRoots(const Instances& plants);
void addShrubs(std::vector<fire::Trunk>& roots,const std::vector<ColliderPost>& shrubs);
inline bool softPlant(Model m) { return m >= Model::BushA && m <= Model::PalmettoB; }

                                                                                          
struct Placement;
std::vector<ColliderBox> buildingBoxes(const Placement& p);

std::vector<glm::vec3> collisionSurface(const town::Plan& plan,grid::CellCoord cell,
                                        const std::vector<Placement>& buildings);
CellColliders cellColliders(const town::Plan& plan, grid::CellCoord cell);

}                  
