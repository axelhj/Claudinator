                                                                                             
                                                                                               
                                                                                            
                                                                                               
                                                                                           
                                                                                   
                                                                                            
                                                                                        
                                                                                              
                                                                                             
                                    
#pragma once

#include "fx/particles.hpp"
#include "gen/colliders.hpp"
#include "physics.hpp"
#include "traffic/obstacle.hpp"
#include "vehicle.hpp"
#include "vehicle_draw.hpp"

#include <glm/glm.hpp>

#include <cstdint>
#include <memory>
#include <optional>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace traffic { class Traffic; }

class Cars {
public:
    static constexpr float kReach = 1.6f;                                        
    static constexpr float kFarAway = 400.0f;                                             
    static constexpr float kWreck = 40.0f;                                                          
    static constexpr float kTippedTime = 2.0f;                         
    static constexpr float kSmokeSpeed = 30.0f;                                         
    static constexpr float kFireAfter = 8.0f;                                        
    static constexpr float kBurnTime = 7.0f;                                    
    static constexpr std::uint64_t kNone = ~std::uint64_t(0);

    explicit Cars(phys::World& world) : world_(world) {}
    ~Cars();
    Cars(const Cars&) = delete;
    Cars& operator=(const Cars&) = delete;

    void addCell(const gen::CellColliders& c);
    void dropCell(grid::CellCoord cell);

                                                                                         
                             
    bool enter(glm::vec3 feet, float reach = kReach);
                                                                                
    glm::vec3 leave();
    bool driving() const { return driving_ >= 0; }
    int drivingIndex() const { return driving_; }                                           
    bool flip() { return driving() && driven_[std::size_t(driving_)].vehicle->flip(); }              
                                                                          
    void adopt(std::unique_ptr<phys::Vehicle> vehicle, gen::Model model, glm::vec3 paint, bool drive = true);
    glm::vec3 drivenPaint() const { return driven_[std::size_t(driving_)].paint; }
    void respawn(JPH::BodyID old,gen::Model model,glm::vec3 paint,glm::dvec3 at,float yaw);
    void transferDriver(const Cars& from,glm::dvec3 position);
    gen::Model drivenModel() const { return driving() ? driven_[std::size_t(driving_)].model : gen::Model::Count; }
    phys::Vehicle* driven() { return driving() ? driven_[std::size_t(driving_)].vehicle.get() : nullptr; }
    const phys::Vehicle* driven() const { return driving() ? driven_[std::size_t(driving_)].vehicle.get() : nullptr; }

    void drive(const phys::DriveInput& in, float dt);                           
    void afterStep();                                                    
                                                                                                 
    void update(glm::vec3 focus);

                                                                                       
    void adoptWreck(std::unique_ptr<phys::Vehicle> vehicle,glm::vec3 paint,float age);
    void wakeInBlast(glm::dvec3 centre,float radius,bool eraseSlots=true);
    void ignite(JPH::BodyID id,traffic::Traffic& traffic,bool directBlast=false);
    phys::Vehicle* target(JPH::BodyID id);
    void hurt(const std::vector<phys::Crash>& crashes, float dt);
    std::uint64_t drivenId() const { return driving() ? driven_[std::size_t(driving_)].slot : kNone; }
                                                       
    float damage(std::uint64_t id) const;
                                                                                            
    void fires(std::vector<fx::Source>& out) const;
    float smoking(std::uint64_t id) const;
    struct Blast {
        glm::vec3 at{0.0f};
        std::uint64_t id = kNone;
        bool driven = false;                                                      
        glm::vec3 out{0.0f};
        bool reported = false;
    };
    std::vector<Blast> takeBlasts() { return std::exchange(blasts_, {}); }

    void draws(float alpha, std::vector<VehicleDraw>& out) const;
                                                        
    void vehicles(std::vector<phys::Vehicle*>& out) {
        for (Driven& d : driven_) out.push_back(d.vehicle.get());
    }
                                                             
    void obstacles(std::vector<traffic::Obstacle>& out) const;
                                                                                             
    const std::vector<glm::dvec3>& hidden() const { return hidden_; }

private:
    struct Parked {
        gen::Plant plant;                                                                  
        glm::dvec3 slot;               
        JPH::BodyID body;
        grid::CellCoord cell{};
        bool moved = false;
    };
    struct Driven {
        std::unique_ptr<phys::Vehicle> vehicle;
        gen::Model model;
        glm::vec3 paint;
        std::uint64_t slot;
        std::optional<glm::dvec3> slotPosition;
        gen::Plant original{};
        grid::CellCoord cell{};
        float damage = 0.0f, tipped = 0.0f;
        float smoke = -1.0f;                                                
        bool burnt = false, restoreSlot = true, patrolWreck = false;
    };
    static std::uint64_t slotKey(glm::dvec3 p);
    int promote(Parked p);
    void refreshHidden();
    void explode(Driven& d,bool reported=false);

    phys::World& world_;
    std::unordered_map<std::uint64_t, std::vector<Parked>> cells_;                
    std::vector<Driven> driven_;
    std::vector<Blast> blasts_;
    std::unordered_set<std::uint64_t> taken_;                         
    std::vector<glm::dvec3> hidden_;
    int driving_ = -1;
    std::uint64_t adopted_ = 0;
};
