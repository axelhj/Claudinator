                                                                                            
                                                                        
                                                                                    
                                                                                           
                                                                                              
                                                   
                                                                                              
                                                                                          
                                                                                            
                                                                    
#pragma once

#include "anim/animator.hpp"
#include "crowd/walker.hpp"
#include "crowd/car_response.hpp"
#include "fx/particles.hpp"
#include "people.hpp"
#include "physics.hpp"
#include "ragdoll.hpp"
#include "traffic/lanes.hpp"
#include "traffic/obstacle.hpp"
#include "weapons.hpp"

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <memory>
#include <utility>
#include <vector>

class SpawnView;
namespace traffic { class Traffic; }

namespace crowd {

class Crowd {
public:
    static constexpr int kWalkers = 40;
    static constexpr float kSpawnNear = 35.0f, kSpawnFar = 110.0f, kDespawn = 140.0f;
    static constexpr float kRadius = 0.25f;                     
    static constexpr float kKnockSpeed = 6.0f;                                                       

    Crowd(const People& variants, phys::World& world, std::uint64_t seed) : variants_(variants), world_(world), seed_(seed) {}
                                                                                                
                                                                                              
    using Injury=std::function<void(std::uint64_t,glm::dvec3,bool)>;
    void onInjury(Injury handler) { injury_=std::move(handler); }
    std::uint64_t witness(glm::dvec3 at,double range) const {
        std::uint64_t id=0;
        for (const Person& p:people_) {
            if (p.incapacitated || p.doll || p.burning>0 || p.walker.down()) continue;
            const auto pos=p.walker.precisePosition();
            const auto distance=glm::distance(at,glm::dvec3(pos.x,p.y+1.6f,pos.y));
            if (distance<range) range=distance,id=p.id;
        }
        return id;
    }
    void setBusy(std::function<float(glm::dvec2)> busy) { busy_ = std::move(busy); }
    static int target(float busy) { return std::clamp(int(std::lround(float(kWalkers) * busy)), 1, kWalkers); }
    ~Crowd();
    Crowd(const Crowd&) = delete;
    Crowd& operator=(const Crowd&) = delete;

    void setWalks(std::shared_ptr<const traffic::Lanes> walks) { walks_ = std::move(walks); }
    bool ready() const { return walks_ != nullptr; }

                                                                                           
    void update(glm::vec3 player, glm::vec3 playerVel, glm::vec2 aim, const std::function<bool(glm::dvec2)>& loaded,
                const std::vector<traffic::Obstacle>& cars, float dt, bool deferSpawn = false, traffic::Traffic* chase = nullptr, const CarTarget* target = nullptr);
    void populate(glm::vec3 player, const std::function<bool(glm::dvec2)>& loaded,
                  const SpawnView* view, int budget);
                                                                                            
                                                                                    
    bool hit(JPH::BodyID id, glm::vec3 point, glm::vec3 impulse, bool bullet = false,bool player=false);
    void provoke(glm::vec3 at);
    std::vector<weapons::Fired> takeShots() { return std::exchange(shots_, {}); }
    void weaponsDraws(std::vector<weapons::Draw>& out) const;
    int hostiles() const;
    float takeMeleeDamage() { return std::exchange(meleeDamage_, 0.0f); }
    const std::optional<CarInteraction>& carInteraction() const { return carInteraction_; }
    void ignite(JPH::BodyID id, glm::vec3 source,bool player=false);
    void blast(glm::vec3 at, float radius,bool player=false);
    void fires(std::vector<fx::Source>& out) const;
                                                                                         
    void throwRider(int variant,const glm::mat4& bike,std::vector<glm::mat4> nodes,glm::vec3 velocity);
    void stepOut(glm::vec3 feet, float yaw, int variant = -1);                 
                                                                                           
                                               
    void draws(std::vector<int>& variants, std::vector<glm::dvec3>& feet, std::vector<glm::mat4>& joints) const;

                                                                     
    void obstacles(std::vector<traffic::Obstacle>& out) const;
    int count() const { return int(people_.size()); }
    int ragdolls() const;
    const traffic::Lanes* walks() const { return walks_.get(); }
    const Walker& walker(int i) const { return people_[std::size_t(i)].walker; }

private:
    struct Person {
        std::shared_ptr<const traffic::Lanes> graph;
        Walker walker;
        anim::Animator animator;
        float y;
        int variant;
        std::uint64_t id;
        JPH::BodyID body;
        std::unique_ptr<phys::Ragdoll> doll;
        float lying = 0.0f, burning = 0.0f, burnDamage = 0.0f;
        weapons::Id weapon = weapons::Id::Count;
        float hostility = 0.0f, nextShot = 0.0f, recoil = 0.0f;
        bool tookCar = false, incapacitated = false, grounded = false;
        CarResponse carResponse{};
        float punch = 0;
        glm::vec3 blow{0.0f}, blowAt{0.0f};                                               
    };
    void spawn(glm::vec3 player, const std::function<bool(glm::dvec2)>& loaded, const SpawnView* view);
    void add(int lane,double s,glm::dvec2 p,float y,int variant,std::shared_ptr<const traffic::Lanes> paths={});
    void separate(glm::vec3 player, glm::vec3 playerVel);
    void updateHostility(Person& person, Threats& t, glm::vec3 player, float dt, traffic::Traffic* chase, const CarTarget* carTarget);
    std::vector<weapons::Fired> shots_;
    unsigned shotSerial_ = 0;
    float meleeDamage_ = 0;
    std::optional<CarInteraction> carInteraction_;
    std::optional<std::uint64_t> assaultOwner_;
    Injury injury_;
    void reportInjury(const Person& p,bool player) const {
        const auto pos=p.walker.precisePosition();
        if (injury_) injury_(p.id,{pos.x,p.y,pos.y},player);
    }
    void fall(Person& p,bool player=false);
    void rise(Person& p);
    void remove(Person& p);

    const People& variants_;
    phys::World& world_;
    std::uint64_t seed_;
    std::shared_ptr<const traffic::Lanes> walks_;
    std::vector<Person> people_;
    std::uint64_t spawned_ = 0;
    std::function<float(glm::dvec2)> busy_;
};

}                    
