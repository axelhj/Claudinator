                                                                                          
                                                                                             
                                                                                         
                                                                    
#pragma once

#include "fence_draw.hpp"
#include "gen/fence.hpp"
#include "grid.hpp"
#include "physics.hpp"

#include <glm/glm.hpp>

#include <cstdint>
#include <optional>
#include <unordered_map>
#include <utility>
#include <vector>

namespace fire { class Scene; class History; }
namespace fx { struct Source; }

class WorldSave;
namespace phys {

class Fences {
    friend class ::WorldSave;
    friend class fire::History;
    std::vector<std::uint64_t> unloadedDamage_;
public:
    static constexpr float kMass = 20.0f;           
    static constexpr float kDrawRange = 150.0f;                                                   

    explicit Fences(World& world) : world_(world) {}
    ~Fences();
    Fences(const Fences&) = delete;
    Fences& operator=(const Fences&) = delete;

    void add(grid::CellCoord cell, const std::vector<gen::FencePanel>& panels,
             const std::vector<gen::FencePanel>& hedges={}, const fire::Cell* damage=nullptr);
    std::optional<gen::FenceStyle> shoot(JPH::BodyID body, glm::vec3 direction);
    void ignite(glm::dvec3 at,float radius);
    void updateFire(float dt,fire::Scene& scene);
    void fires(std::vector<fx::Source>& out) const;
    void remove(grid::CellCoord cell);
                                                                           
    void blast(glm::vec3 at,float radius);
    void pushThrough(JPH::BodyID mover, glm::vec3 movement, bool vehicle);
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
        grid::CellCoord cell{};
        glm::vec2 local{};
    };
    struct Burning {
        grid::CellCoord cell;
        std::size_t index;
        glm::vec2 local;
        glm::dvec3 at;
        float age, duration;
    };
    struct Fallen {
        std::size_t index;
        glm::vec3 rest;
        JPH::RVec3 at;
        JPH::Quat rotation;
        JPH::Vec3 linear, angular;
        bool active;
    };
    World& world_;
    std::unordered_map<std::uint64_t, std::vector<Panel>> cells_;
    // Panel vectors are immutable between cell add and remove.
    std::unordered_map<std::uint32_t, Panel*> byBody_;
    std::unordered_map<std::uint64_t, std::vector<Fallen>> fallen_;
    std::vector<Burning> burning_;
    std::vector<glm::vec3> knocks_;
};

}                   
