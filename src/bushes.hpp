                                                                                            
                                                                                              
                                                                                        
                                                                                      
#pragma once

#include "gen/colliders.hpp"
#include "grid.hpp"
#include "traffic/obstacle.hpp"

#include <glm/glm.hpp>

#include <cstdint>
#include <unordered_map>
#include <vector>

namespace phys {

                                                                                        
struct BushBend {
    glm::dvec3 base{0.0};
    float height = 1.0f;
    glm::vec2 by{0.0f};
};

struct PlantBends {
    std::vector<BushBend> bushes;
    std::vector<traffic::Obstacle> vehicles;
};

class Bushes {
public:
    static constexpr float kStiffness = 14.0f;                                                
    static constexpr float kDamping = 2.2f;           
    static constexpr float kMaxBend = 1.3f;                                                   
    static constexpr float kSlow = 0.05f;                                                        
    static constexpr float kMaxSlow = 1.2f;                                               

    void add(grid::CellCoord cell, const std::vector<gen::ColliderPost>& bushes);
    void remove(grid::CellCoord cell);
    void prune(grid::CellCoord cell,const fire::Cell& damage);
                                                                                              
                                                                       
    std::vector<float> update(const std::vector<traffic::Obstacle>& pushers, float dt);
                                                                                   
    void bends(glm::vec3 focus, std::size_t max, std::vector<BushBend>& out) const;
    PlantBends visible(glm::vec3 focus) const;
    std::size_t count() const;

private:
    struct Bush {
        glm::vec3 base{0.0f}, local{0.0f};
        float radius = 0.5f, height = 1.0f;
        glm::vec2 off{0.0f}, vel{0.0f};                                          
        float free = 1e9f;                                    
        bool still() const { return off == glm::vec2(0.0f) && vel == glm::vec2(0.0f); }
    };
    std::unordered_map<std::uint64_t, std::vector<Bush>> cells_;
    std::vector<traffic::Obstacle> vehicles_;
};

}                   
