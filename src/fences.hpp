                                                                                          
                                                                                             
                                                                                         
                                                                    
#pragma once

#include "fence_draw.hpp"
#include "gen/fence.hpp"
#include "grid.hpp"
#include "physics.hpp"

#include <glm/glm.hpp>

#include <cstdint>
#include <unordered_map>
#include <utility>
#include <vector>

namespace phys {

class Fences {
public:
    static constexpr float kMass = 20.0f;           
    static constexpr float kDrawRange = 150.0f;                                                   

    explicit Fences(World& world) : world_(world) {}
    ~Fences();
    Fences(const Fences&) = delete;
    Fences& operator=(const Fences&) = delete;

    void add(grid::CellCoord cell, const std::vector<gen::FencePanel>& panels);
    void remove(grid::CellCoord cell);
                                                                           
    void blast(glm::vec3 at,float radius);
    void update(glm::vec3 focus);
    void draws(glm::vec3 focus, std::vector<FenceDraw>& out, std::vector<FenceHole>& holes) const;
    std::size_t count() const;
                                                     
    std::vector<glm::vec3> takeKnocks() { return std::exchange(knocks_, {}); }

private:
    struct Panel {
        gen::FencePanel spec;                                                      
        JPH::BodyID body;
        glm::vec3 rest{0.0f};                           
        bool knocked = false;
    };
    World& world_;
    std::unordered_map<std::uint64_t, std::vector<Panel>> cells_;
    std::vector<glm::vec3> knocks_;
};

}                   
