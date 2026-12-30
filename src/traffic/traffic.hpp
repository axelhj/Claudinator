                                                                                           
                                                            
                                                                                           
                                                                                               
                                                                                           
                                                                                          
                                                                                    
                                                                                             
                                                                                            
                                                                                              
                                                                                             
#pragma once

#include "junction.hpp"
#include "physics.hpp"
#include "fx/particles.hpp"
#include "traffic/driver.hpp"
#include "traffic/lanes.hpp"
#include "traffic/obstacle.hpp"
#include "vehicle.hpp"
#include "seat_frame.hpp"
#include "vehicle_draw.hpp"

#include <glm/glm.hpp>

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <unordered_map>
#include <vector>

class SpawnView;

namespace traffic {

class Traffic {
public:
    static constexpr int kCars = 24;
    static constexpr float kSpawnNear = 70.0f, kSpawnFar = 200.0f, kDespawn = 260.0f;
    static constexpr float kJunctionPatience = 6.0f;                                  
    static constexpr float kCaughtReach = 7.0f, kCaughtTime = 2.0f, kChaserRespawn = 12.0f;
    static constexpr int kTaxiShare = 8;
    static constexpr float kJackSpeed = 8.0f;                                              

    Traffic(phys::World& world, std::uint64_t seed) : world_(world), seed_(seed) {}
    ~Traffic();
    Traffic(const Traffic&) = delete;
    Traffic& operator=(const Traffic&) = delete;

    void setLanes(std::shared_ptr<const Lanes> lanes) { lanes_ = std::move(lanes); }
    // Apply the slider to ordinary road users. Mission pursuits can
    // always enter, including in cells whose target rounds down to zero.
    void setDensity(int percent);
    int target(grid::CellCoord cell) const;
    bool ready() const { return lanes_ != nullptr; }

                                                                                          
                                                     
    void update(glm::vec3 player, const std::function<bool(glm::dvec2)>& loaded,
                const std::vector<Obstacle>& others, float dt, bool deferSpawn = false);
    void populate(glm::vec3 player, const std::function<bool(glm::dvec2)>& loaded,
                  std::vector<Obstacle> all, const SpawnView& view, int budget, bool driving = false, bool flying = false);
    void drive(float dt);                                            
                                                                                      
    void setChase(bool on);
    void setHostileChase(bool on) { hostileChase_ = on; }
    std::optional<glm::vec3> chaseDoor(glm::vec3 from) const;
    bool boardHostile(glm::vec3 at, int variant);
    bool caught() const { return caught_ >= kCaughtTime; }
    std::optional<glm::vec2> chaser() const;                
                                                                                   
    struct Taken {
        std::unique_ptr<phys::Vehicle> vehicle;
        gen::Model model;
        glm::vec3 paint, door;
        int id;
        bool occupied=true;
    };
                                                                                             
    std::optional<Taken> takeCar(glm::vec3 feet, float reach);
    std::optional<Taken> takeBurning(JPH::BodyID id);
    void afterStep();
    void ignite(JPH::BodyID id);
    void fires(std::vector<fx::Source>& out) const;

    void draws(float alpha, std::vector<VehicleDraw>& out) const;
                                                                   
    struct Seat {
        gen::Model model;
        SeatFrame frame;
        int id;
        float steer;
        int variant = -1;
    };
    void seats(float alpha, std::vector<Seat>& out,bool riders=false) const;
    void obstacles(std::vector<Obstacle>& out) const;
    void vehicles(std::vector<phys::Vehicle*>& out) {
        for (Car& c : cars_) out.push_back(c.vehicle.get());
    }
    int count() const { return int(cars_.size()); }
    const phys::Vehicle& vehicle(int i) const { return *cars_[std::size_t(i)].vehicle; }
    const Driver* driver(int i) const { return &cars_[std::size_t(i)].driver; }

private:
    struct Car {
        std::unique_ptr<phys::Vehicle> vehicle;
        Driver driver;
        gen::Model model;
        glm::vec3 paint;
        phys::DriveInput input;
        float waiting = 0.0f, wrecked = 0.0f;                                               
        int id;
        bool chaser = false;
        std::shared_ptr<const Lanes> graph;
        float burning = 0.0f;
        int hostileDriver = -1;
    };
    const Car* chaseCandidate(glm::vec3 from) const;
    static glm::vec3 door(const Car& car);
    static Sense sense(Car& c, const std::vector<Obstacle>& all, int self);
    void spawn(glm::vec3 player, const std::function<bool(glm::dvec2)>& loaded,
               const std::vector<Obstacle>& all, bool chaser, const SpawnView* view = nullptr, bool driving = false, bool flying = false);

    phys::World& world_;
    std::uint64_t seed_;
    std::shared_ptr<const Lanes> lanes_;
    std::vector<Car> cars_;
    int density_=100;
    bool thinning_=false;
    void thin(glm::vec3 player,const SpawnView& view);
    town::JunctionMap<int> held_;
    std::uint64_t spawned_ = 0;
    bool chase_ = false, hostileChase_ = false;
    float caught_ = 0.0f, lost_ = 1e9f;                                          
};

}                      
