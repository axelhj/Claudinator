                                                                                           
                                                                                               
                                                                                              
                                                                
                                                                                        
                                                                                          
                                                                                          
                                                                                             
                        
                                                                                          
                                                                                  
                                                                                            
                 
#pragma once
#include "fire.hpp"
#include "detonation.hpp"
#include "smoke.hpp"

#include "anim/animator.hpp"
#include "boarding.hpp"
#include "boats.hpp"
#include "bushes.hpp"
#include "camera.hpp"
#include "cars.hpp"
#include "crash.hpp"
#include "crowd/crowd.hpp"
#include "crowd/sidewalks.hpp"
#include "fences.hpp"
#include "car_camera.hpp"
#include "follow_camera.hpp"
#include "physics.hpp"
#include "plan.hpp"
#include "planes.hpp"
#include "trains.hpp"
#include "player.hpp"
#include "traffic/traffic.hpp"
#include "workers.hpp"
#include "weapons.hpp"
#include "air_round.hpp"
#include "gen/interior.hpp"
#include "window_jump.hpp"

#include <glm/glm.hpp>

#include <cstdint>
#include <future>
#include <memory>
#include <mutex>
#include <optional>
#include <ranges>
#include <unordered_map>
#include <vector>

class Play {
public:
    static constexpr int kColliderRing = 1;                                         
    static constexpr int kDropRing = 2;                                           
    static constexpr float kCarRange = CarCamera::kNearRange, kCarHeight = 0.5f;
    static constexpr float kKnockSpeed = 3.0f;                                         
    static constexpr float kShotRange = 150.0f;      
    static constexpr float kShotImpulse = 45.0f;                                            

                                                                                             
    Play(const town::Plan& plan, const People* people);
    ~Play();

                                                                                             
                                                                                          
    static glm::dvec2 onSidewalk(const town::Plan& plan, glm::dvec2 p, float& yaw);

                                                                                        
    void teleport(glm::dvec2 at, Camera& camera);
    void spawn(glm::dvec2 xz, float yaw);
    bool spawnStarter();
    const std::vector<weapons::Table>& weaponTables() const { return supplies_.tables; }
    bool spawnAtStation(int station);
    bool atTicketMachine() const;
    bool toggleInterior();
    fire::Scene& fires() { return fires_; }
    struct PreparedBlast {
        struct Site {
            grid::CellCoord cell;
            std::vector<gen::Placement> buildings;
            std::vector<fire::Trunk> trees;
        };
        glm::dvec2 at{};
        double height=0.;
        glm::vec2 slope{};
        std::vector<Site> sites;
    };
    static PreparedBlast prepareBlast(const town::Plan& plan,glm::dvec2 at);
    void battleImpact(glm::dvec2 at,bool bomb,bool direct,bool effects=true,const PreparedBlast* prepared=nullptr);
    void reportBlast(glm::dvec3 at,bool heavy);
    std::vector<smoke::Source> smokeSources() const;
    void stageFire(double elapsed,glm::dvec3 focus);
    const gen::InteriorPlan* interior() const { return interior_ ? &interior_->plan : nullptr; }
    bool insideBuilding() const;
    const gen::InteriorPlan* lobby(glm::dvec3 eye, float dt, float& visibility);
    int interiorFloor() const { return interior_ ? interior_->floor : 0; }
    bool atLift() const;
    bool takeLift(int floor);
                                                                                          
                                                                                              
    void update(const phys::PlayerInput& in, glm::vec2 look, float dt, Camera& camera);
                                                                         
    void populate(const Camera& camera, float aspect, float dt, bool loading = false);
    void debugFlight(const Camera& camera, float dt);
    void spectatorFires(glm::dvec3 eye,float dt) { debugEye_=eye; updateFires(dt,true); }
    void landFromDebugFlight(const Camera& camera, bool resumeMission = false);
                                                               
    void toggleHolster() { equipped_ = !equipped_; }
    void setAiming(bool aiming) { aiming_ = aiming && !cars_.driving() && !boating() && !down(); }
    bool aiming() const { return aiming_; }
                                                                                  
                                                                                         
                                            
    bool toggleCar(float reach = Cars::kReach);
    bool boatHelm(glm::dvec3& feet, std::vector<glm::mat4>& joints) const;
    bool hijackBoat() { return boats_.hijack(waterTime_.value_or(float(time_))); }
    const phys::Boat* boat() const { return boats_.driven(); }
                                                                                        
    bool boarding() const { return board_ && !board_->seated(); }
    void setDrive(const phys::DriveInput& in) { drive_ = in; }
    bool driving() const { return cars_.driving() && !boarding(); }
    bool flying() const { return planes_.flying(); }
    bool boating() const { return boats_.driven() != nullptr; }
    void setWaterTime(float seconds) { waterTime_ = seconds; }
    void boats(glm::dvec3 eye, float seconds, std::vector<BoatDraw>& out) const {
        boats_.draws(eye, world_.alpha(), seconds, out, carCam_.view == CarCamera::View::FirstPerson);
    }
    const auto& wake() const { return boats_.wake(); }
    bool riding() const { return riding_ >= 0; }                                             
    bool board(float reach);                                                                         
    const Trains& trains() const { return trains_; }
    void trains(glm::dvec3 near, std::vector<TrainDraw>& out) const {
        trains_.draws(near, 3000.0, out, carCam_.view == CarCamera::View::FirstPerson ? riding_ : -1);
    }
    double time() const { return time_; }                                 
    void setFlight(const phys::FlightInput& in) { planes_.setInput(in); }
    void toggleGear() { planes_.toggleGear(); }                  
    const phys::Aircraft* plane() const { return planes_.flown(); }                           
    const phys::Aircraft* runningJet(glm::dvec3 near, double reach) const { return planes_.runningJet(near, reach); }
    void planes(std::vector<AircraftDraw>& out) const { planes_.draws(world_.alpha(), out, carCam_.view == CarCamera::View::FirstPerson); }
    bool flipCar() { return cars_.flip(); }                                               
    void cameraKey(CarCamera::View v) {
        if (onFoot()) footFirstPerson_ = v == CarCamera::View::FirstPerson;
        else if (cars_.driving() || flying() || boating() || riding()) carCam_.press(v, driving());
    }
    void setCarView(CarCamera::View v) { carCam_.select(v); }
    CarCamera::View vehicleView() const { return carCam_.view; }
    bool cameraInCabin() const {
        return vehicleView() == CarCamera::View::FirstPerson &&
               (flying() || riding() || (driving() && !gen::isBike(cars_.drivenModel())));
    }
    void inheritCameraModes(const Play& from) {
        footFirstPerson_ = from.footFirstPerson_;
        carCam_.select(from.vehicleView());
    }
    bool firstPerson() const { return onFoot() && (footFirstPerson_ || insideBuilding()); }
    static constexpr float kEyeHeight = 1.62f;                    
    bool inTaxi() const { return cars_.drivenModel() == gen::Model::Taxi; }
    std::uint64_t carId() const { return cars_.drivenId(); }                        
    float carDamage(std::uint64_t id) const { return cars_.damage(id); }
                                                                     
    bool onFoot() const { return player_ && !spawnPending_ && !cars_.driving() && !flying() && !boating() && !riding() && !down(); }
    bool shoot(const Camera& camera, bool held = false);
    bool armedAircraft() const;
    bool fireAircraft(weapons::AirWeapon weapon);
    bool firePayload();
    std::size_t activeAirRounds() const { return airShots_.size(); }
    void trigger(bool held) { trigger_ = held; }
    void equipFlamethrower() { inventory_.receive(weapons::Id::Flame); equipped_ = true; }
    void selectWeapon(int group) { if (onFoot() && inventory_.select(group)) equipped_ = true; }
    void cycleWeapon(int direction) { if (onFoot() && inventory_.cycle(direction)) equipped_ = true; }
    const weapons::Inventory& inventory() const { return inventory_; }
    void inheritInventory(const Play& from) { inventory_ = from.inventory_; }
    void weaponDraws(const Camera& camera, std::vector<weapons::Draw>& out, bool playing) const;
    weapons::Id lastWeapon() const { return lastWeapon_; }
                                                                                         
    bool shootNearest();
                                                                          
    void knockPlayer(glm::vec3 vel);
                                                    
    bool down() const { return doll_ != nullptr || getUp_ > 0.0f || health_ <= 0.0f; }
    float health() const { return health_; }
    float deathFade() const;
    int deaths() const { return deaths_; }
    void hurtPlayer(float damage);
    bool hitByShot(glm::vec3 from, glm::vec3 dir, float reach, float damage, weapons::Id weapon = weapons::Id::Pistol);
    int shotsFired() const { return shots_; }
    std::vector<weapons::Fired> takeHostileShots() { return std::exchange(hostileShots_, {}); }
                                                                                            
    void vehicles(std::vector<VehicleDraw>& out) const;
    const traffic::Traffic& traffic() const { return traffic_; }
    int pedestrianCount() const { return crowd_ ? crowd_->count() : 0; }
    void setChase(bool on) { traffic_.setChase(on); }                                  
                                                                       
    void fences(std::vector<phys::FenceDraw>& out, std::vector<phys::FenceHole>& holes) const {
        fences_.draws(focus_, out, holes);
    }
    std::size_t fencePanels() const { return fences_.count(); }
                                               
    const std::vector<fx::Particle>& particles() const { return particles_.all(); }
    static constexpr float kBlastReach = 9.0f;                                               
    static constexpr auto kWind=smoke::kWind;
    const std::vector<blast::Event>& detonations() const { return detonations_; }
    auto blasts() const { return detonations_ | std::views::transform([](const auto& e){return e.at;}); }
    int blownUp() const { return blownUp_; }
                                                               
    std::vector<phys::BushBend> bends() const {
        std::vector<phys::BushBend> out;
        bushes_.bends(focus_, 8, out);
        return out;
    }
    std::vector<glm::vec3> takeKnocks() { return fences_.takeKnocks(); }                            
    const phys::Vehicle* car() const { return cars_.driven(); }                                    
                                                                                             
                                                
    void walkers(std::vector<int>& variants, std::vector<glm::dvec3>& feet, std::vector<glm::mat4>& joints) const;
    static constexpr float kDriversShown = 80.0f;
    const crowd::Crowd* crowd() const { return crowd_ ? &*crowd_ : nullptr; }
    const std::vector<glm::dvec3>& hiddenCars() const { return cars_.hidden(); }
                                                                                         
    bool body(glm::dvec3& feet, std::vector<glm::mat4>& joints) const;
    const anim::Animator* animator() const { return animator_ ? &*animator_ : nullptr; }

    bool spawned() const { return player_ != nullptr; }
    bool onGround() const { return player_ && player_->onGround(); }
                                                                          
    bool settled() const;
    bool controllable() const;
    glm::vec3 drawnFeet() const;
    glm::vec3 focus() const { return focus_; }                                      
    float yaw() const { return player_ ? player_->yaw() : 0.0f; }
    float speed() const;                                                                      
    std::size_t colliderCells() const { return cells_.size(); }
    phys::World& world() { return world_; }

private:
    struct Cell {
        grid::CellCoord cell;
        bool loaded = false;
        std::vector<JPH::BodyID> bodies;
        std::vector<std::vector<JPH::BodyID>> buildingBodies;
        std::vector<gen::Placement> buildings;
        std::vector<std::vector<JPH::BodyID>> extras{};
        std::vector<gen::ColliderPost> posts{};
        std::vector<JPH::BodyID> postBodies{};
        std::size_t missingTrees=0;
    };
    struct ActiveInterior {
        gen::InteriorPlan plan;
        std::vector<JPH::BodyID> replaced;
        std::vector<JPH::BodyID> bodies;
        grid::CellCoord cell;
        int floor = 0;
        std::optional<WindowJump> jump{};
    };
    fire::Scene fires_;
    std::optional<glm::dvec3> debugEye_;
    double nextHeat_=0;
    void applyRuins(Cell& cell);
    void refreshPosts(Cell& cell);
    void loadCombustibles(Cell& cell,gen::CellColliders& colliders);
    std::uint64_t fireRevision_=0;
    void updateFires(float dt, bool spectator=false);
    void igniteNear(glm::dvec3 point, float radius, bool blast = false);
    void closeInterior();
    void rebuildInterior(int floor);
    bool openInterior(glm::vec2 input);
    void updateInterior(const phys::PlayerInput& input);
    std::optional<ActiveInterior> interior_;
    std::optional<gen::InteriorPlan> lobby_;
    float lobbyBlend_ = 0.f;
    void streamColliders(glm::dvec2 at, bool debug = false);
    bool loaded(glm::dvec2 at) const;
    bool fire(glm::vec3 from, glm::vec3 dir, bool held = false);
    void addWeaponTableCollider(const weapons::Table& table);
    void bulletHit(JPH::BodyID id, glm::vec3 point, glm::vec3 dir, const weapons::Spec& spec);
    void strike(glm::vec3 from, glm::vec3 dir, const weapons::Spec& spec, bool flame, bool central);
    void resolveStrike(JPH::BodyID id, glm::vec3 point, glm::vec3 from, glm::vec3 dir, const weapons::Spec& spec, bool flame);
    void updateAirWeapons(float dt);
    void drawAirWeapons(std::vector<weapons::Draw>& out) const;
    void updateWeapons(float dt);
    void updateCrowd(glm::vec3 focus, glm::vec2 aim, const std::vector<traffic::Obstacle>& cars, float dt);
    void rocketBurst(glm::vec3 at);
    void incendiaryBurst(glm::dvec3 at);
    void blastWave(glm::dvec3 centre,bool heavy=false);
    void updateHealth(float dt);
    void updateFireDamage(const std::vector<fx::Source>& fires, float dt);
    void stepPlayer(const phys::PlayerInput& input);
    void hitByCar(const std::vector<traffic::Obstacle>& moving);
                                                                                         
    void pushBushes(const std::vector<traffic::Obstacle>& moving, const phys::Vehicle* car, float dt);
    void updateDoll(float dt);
    void explosions();                                                                
    void clearBoarding();
    void updateGraphs(glm::dvec2 at);
    void populateAround(glm::vec3 focus, const SpawnView& view, float dt);
    void updateBoarding(float dt);                   
                                                                                                 
    static void inCar(const glm::mat4& body, const boarding::Person& p, const std::vector<glm::mat4>& pose,
                      glm::dvec3& feet, std::vector<glm::mat4>& out);
    struct SittingPose {
        std::vector<glm::mat4> nodes;
        float crown = 0.0f;
    };
    const SittingPose& sitting(int variant) const;
    void atWheel(gen::Model model, float steer, int variant, const glm::mat4& body,
                 glm::dvec3& feet, std::vector<glm::mat4>& out) const;
    const crowd::CarInteraction* carAssault() const;
    boarding::Person boardPose(const glm::mat4& body) const;
    void boardingSkin(const boarding::Person& person, std::vector<glm::mat4>& skin) const;
    static int driverLook(int car);                                     

    const town::Plan& plan_;
    const People* people_;
    phys::World world_;
    std::unique_ptr<phys::Player> player_;
    Cars cars_{world_};                                      
    Planes planes_{world_, plan_};
    sea::Boats boats_{world_, plan_};
    std::optional<float> waterTime_;
    Trains trains_{plan_.railway()};
    double time_ = 0.0;
    int riding_ = -1;                               
    glm::vec2 rideLook_{0.0f};
    void trainCamera(glm::vec2 look, float dt, Camera& camera);
    void vehicleCamera(glm::vec2 look, float dt, const CarCamera::Cast& cast, Camera& camera);
    phys::Fences fences_{world_};
    phys::Bushes bushes_;
    fx::Particles particles_;
    std::vector<blast::Event> detonations_;
    std::vector<blast::Plume> plumes_;
    std::vector<smoke::Source> mobileSmoke_;
    int blownUp_ = 0;
    glm::vec3 focus_{0.0f};                                 
    traffic::Traffic traffic_;
    struct GraphWindow {
        glm::ivec2 cell;
        traffic::Lanes lanes, walks;
    };
    std::future<GraphWindow> graphPending_;
    std::optional<glm::ivec2> graphAt_;
    std::optional<crowd::Crowd> crowd_;                             
    phys::DriveInput drive_;
    FollowCamera follow_;
    glm::dvec3 followOrigin_{0.0};
    bool footFirstPerson_ = false;
    CarCamera carCam_;
    bool spawnPending_ = false, mapArrival_ = false, debugLanding_ = false;
    bool arrivalReady(glm::dvec2 at) const;
    glm::dvec3 moveToDestination(glm::dvec3 feet);
    glm::dvec2 spawnAt_{0.0};
    float spawnYaw_ = 0.0f;
    std::optional<float> spawnFloor_;
    int settledSteps_ = 0;
    bool arrival_ = true;
    float populationBoost_ = 0.0f;
    std::optional<anim::Animator> animator_;
    bool equipped_ = false, aiming_ = false;
    float lastYaw_ = 0.0f;
    std::unique_ptr<phys::Ragdoll> doll_;                                     
    float fallPeak_ = 0.0f;
    float dollTime_ = 0.0f, getUp_ = 0.0f;
    bool upFront_ = false;
    float health_ = 1.0f, deathAge_ = 0.0f, fadeIn_ = 0.0f;
    int deaths_ = 0;
    int shots_ = 0;
    weapons::Id lastWeapon_ = weapons::Id::Pistol;
    weapons::Inventory inventory_;
    weapons::Supply supplies_ = weapons::supplies(plan_);
    std::optional<weapons::Starter> starter_;
    struct Rocket { glm::vec3 at, dir; float remaining; };
    std::vector<Rocket> rockets_;
    struct AirShot { weapons::AirRound flight; JPH::BodyID source; };
    std::vector<AirShot> airShots_;
    struct FirePatch { glm::dvec3 at; double start,end; };
    std::vector<FirePatch> firePatches_;
    float missileCooldown_ = 0, cannonCooldown_ = 0;
    bool leftRail_ = true;
    std::vector<weapons::Fired> hostileShots_;
    bool trigger_ = false;
    float barrelAngle_ = 0.0f;
    std::optional<boarding::Sequence> board_;                                          
    bool boardingStarted_ = false;
    int jacked_ = -1;                                                                     
    std::optional<anim::Animator> jackedAnim_;
    mutable std::vector<SittingPose> sitting_;
    phys::CrashKicks kicks_;
    std::unordered_map<std::uint64_t, Cell> cells_;
    std::mutex doneMutex_;
    std::vector<gen::CellColliders> done_;                                           
    Workers workers_{1};                                                                  
};
