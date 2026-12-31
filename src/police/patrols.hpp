#pragma once

#include "anim/animator.hpp"
#include "police/duty.hpp"
#include "police/signals.hpp"
#include "police/garage.hpp"
#include "ragdoll.hpp"
#include "traffic/driver.hpp"
#include "traffic/obstacle.hpp"
#include "vehicle_draw.hpp"
#include "weapons.hpp"

#include <algorithm>
#include <memory>
#include <span>

class Play;
class People;
namespace fx { struct Source; }

namespace police {

struct Officer {
    phys::World& world;
    int look;
    anim::Animator animator;
    JPH::BodyID body;
    glm::dvec3 feet{};
    glm::dvec2 direction{};
    float yaw=0.f,nextShot=1.f,kick=0.f,turn=0.f;
    bool aiming=false,grounded=false;
    weapons::Id weapon=weapons::Id::Pistol;
    std::unique_ptr<phys::Ragdoll> doll;

    Officer(phys::World& w,const anim::Rig& rig,int variant,glm::dvec3 at,float angle,std::uint64_t id);
    ~Officer();
    void fall(const People& people,glm::vec3 impulse);
    void move(glm::dvec3 target,float speed,bool engage,float dt);
};

struct Patrol {
    std::uint64_t id=0;
    Unit kind=Unit::Foot;
    int slot=0;
    bool spotted=false,returning=false,atStation=false,disabled=false,inspecting=false;
    glm::dvec3 at{},home{},velocity{};
    glm::dvec2 goal{},heading{0,1};
    double expires=0.,nextThink=0.,leaveAt=0.,stopped=0.,disabledAt=0.;
    std::shared_ptr<const traffic::Lanes> lanes;
    std::unique_ptr<phys::Vehicle> car;
    std::unique_ptr<traffic::Driver> driver;
    std::vector<std::unique_ptr<Officer>> officers;
    Pad pad{};
    Garage depot;
    JPH::BodyID aircraft;
    float rotor=0.f,door=0.f;
    double damage=0.;
    bool air() const { return kind==Unit::Helicopter; }
    bool motor() const { return !air() && kind!=Unit::Foot; }
    bool active() const;
    glm::dvec3 observer() const;
    glm::dvec3 exit(int seat) const;
    bool boarding(glm::dvec3 player,double now) const;
    gen::Model model() const;
    glm::vec3 paint() const;
    float burnAge(double now) const { return float(std::max(0.,now-disabledAt)); }
    int uniform() const;
};

class Patrols {
public:
    explicit Patrols(Play& play):p_(play) {}
    ~Patrols();
    Patrols(const Patrols&)=delete;
    Patrols& operator=(const Patrols&)=delete;
    void update(glm::dvec3 player,std::span<const traffic::Obstacle> traffic,float dt);
    void afterStep(fx::Particles* effects = nullptr);
    void obstacles(std::vector<traffic::Obstacle>& out) const;
    void vehicles(std::vector<VehicleDraw>& out) const;
    void aircraft(std::vector<AircraftDraw>& out) const;
    void people(std::vector<int>& looks,std::vector<glm::dvec3>& feet,std::vector<glm::mat4>& joints) const;
    void weapons(std::vector<weapons::Draw>& out) const;
    Signals signals() const;
    void smoke(std::span<const fx::Source> fires);
    void fires(std::vector<fx::Source>& out) const;
    bool hit(JPH::BodyID id,double severity,glm::vec3 impulse,bool player);
    void blast(glm::dvec3 at,double radius,bool player);
    void clear();
    void scenario(int level);
    int size() const { return int(units_.size()); }
private:
    Play& p_;
    std::vector<Patrol> units_;
    std::uint64_t serial_=0,shots_=0;
    double nextLand_=0.,nextAir_=0.,nextSmoke_=0.,beat_=0.,investigate_=0.;
    glm::dvec2 smokeSite_{};
    bool scripted_=false;
    double now() const { return clock_; }
    double clock_=0.;
    glm::dvec3 player_{};

    void recruit(bool search,bool smoke,std::span<const traffic::Obstacle> traffic);
    bool land(Patrol& unit,std::span<const traffic::Obstacle> traffic,bool search);
    bool garage(Patrol& unit,std::span<const traffic::Obstacle> traffic);
    bool launch(Patrol& unit);
    void placeCar(Patrol& unit,int lane,double s,glm::dvec3 at,glm::dvec2 heading);
    void walkOut(Patrol& unit,glm::dvec3 feet);
    void drive(Patrol& unit,std::span<const traffic::Obstacle> traffic,float dt);
    void follow(Patrol& unit,std::span<const traffic::Obstacle> traffic,float dt);
    void fly(Patrol& unit,float dt);
    bool sight(const Patrol& unit,double distance) const;
    void retire(Patrol& unit);
    void damage(Patrol& unit,double fraction,bool player);
};

}
