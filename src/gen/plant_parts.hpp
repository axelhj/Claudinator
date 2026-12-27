                                                                                              
                                                                                
                                                                                         
                                                                                             
                                              
#pragma once

#include "rng.hpp"
#include "scene.hpp"

#include <glm/glm.hpp>

#include <cstdint>
#include <vector>

namespace gen::plant {

                                                                                   
enum Pattern : std::uint32_t {
    kSolid = 0, kBroadleaf = 1, kFrond = 2, kNeedles = 3, kBlades = 4, kMoss = 5, kSmallLeaves = 6,
    kFlowers = 7,                                                                  
    kFan = 8,                                                                                
                                                                                           
    kLeafShell = 9, kNeedleShell = 10, kGrassStrands = 11, kTwig = 12,
};
                                                               
inline constexpr float kShellCells = 3.5f;

struct Brush {
    Material material = Material::Bark;
    glm::vec3 tint{1.0f};
    std::uint32_t id = 0;                                                       
};

void vertex(std::vector<Vertex>& out, glm::vec3 p, glm::vec3 n, glm::vec2 uv, const Brush& b);

                                                                                          
void tube(std::vector<Vertex>& out, glm::vec3 a, glm::vec3 b, float ra, float rb, int sides,
          const Brush& brush, float v0 = 0.0f);
                                                                                          
                                                                                        
                                                                     
                                                                                        
void blob(std::vector<Vertex>& out, glm::vec3 c, glm::vec3 r, int detail, float lump, Rng& rng,
          glm::vec3 shadeCentre, const Brush& b, float uvScale = 1.0f);
                                                                                                
                                                                                          
void shell(std::vector<Vertex>& out, glm::vec3 c, glm::vec3 r, int detail, float lump, Rng& rng,
           glm::vec3 shadeCentre, const Brush& b);
                                                                                          
                                                                             
void leafCards(std::vector<Vertex>& out, glm::vec3 c, glm::vec3 r, int count, float size,
               Rng& rng, glm::vec3 shadeCentre, const Brush& b);
                                                
glm::vec3 randomDir(Rng& rng);

                                                                                               
                                                                                                         
                                                                                                
                                                                     
struct Cluster {
    glm::vec3 centre, radii;
};
struct Leafy {
    Pattern pattern = kBroadleaf;
    glm::vec3 tint{1.0f};
    int cards = 22;
    float cardSize = 1.0f;                                    
    float lump = 0.4f;
    int shellDetail = 1;
};
                                                                            
void knot(std::vector<Vertex>& out, glm::vec3 c, float radius, const Brush& bark);
void addCrown(std::vector<Vertex>& out, const std::vector<Cluster>& clusters,
              glm::vec3 shadeCentre, int lod, std::uint64_t seed, const Leafy& leafy);

}                         
