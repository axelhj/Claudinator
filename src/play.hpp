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
#include "play_cell.hpp"
#include "parachute.hpp"
#include "traffic/traffic.hpp"
#include "workers.hpp"
#include "weapons.hpp"
#include "flare.hpp"
#include "air_round.hpp"
#include "air_buildings.hpp"
#include "play_state.hpp"
#include "road_recovery.hpp"
#include "police/patrols.hpp"
#include "residents.hpp"
#include <glm/glm.hpp>
#include <cstdint>
#include <future>
#include <memory>
#include <mutex>
#include <optional>
#include <ranges>
#include <unordered_map>
#include <vector>
namespace battle { class Field; }
class Play {
public:
    static constexpr int kColliderRing = 1, kDropRing = 2;
    static constexpr float kCarRange = CarCamera::kNearRange, kCarHeight = 0.5f;
    static constexpr float kKnockSpeed = 3.0f;                                         
    static constexpr float kShotRange = 150.0f, kShotImpulse = 45.0f;
    Play(const town::Plan& plan, const People* people);
    ~Play();
    static glm::dvec2 onSidewalk(const town::Plan& plan, glm::dvec2 p, float& yaw);
    void teleport(glm::dvec2 at, Camera& camera);
    void spawn(glm::dvec2 xz, float yaw);
    void seatDriver(bool taxi);
    glm::dvec3 travelPosition() const;
    void crossOcean(const Play& old, glm::dvec3 shift);
    bool spawnStarter();
    const std::vector<weapons::Table>& weaponTables() const { return supplies_.tables; }
    bool spawnAtStation(int station,bool airport=false);
    bool atAirTicket() const, atTicketMachine() const;
    bool inSandwichShop(bool counterOnly=false) const, buySandwich();
    bool inArmoury(bool counterOnly=false) const, buyWeapon(weapons::Id);
    bool toggleInterior();
    bool atLadder() const;
    bool climbing(std::uint32_t key) const { return climb_ && climb_->pit.key==key; }
    bool sheltered(double y) const { const auto* d=trench(); return d && y<d->centre.y-1.6; }
    bool inTrench(const battle::Dugout& d) const;
    const battle::Dugout* trench() const;
    fire::Scene& fires() { return fires_; }
    using PreparedBlast = play_state::PreparedBlast;
    static PreparedBlast prepareBlast(const town::Plan& plan,glm::dvec2 at);
    void battleImpact(glm::dvec2 at,bool bomb,bool direct,bool effects=true,const PreparedBlast* prepared=nullptr);
    void bombBurst(glm::dvec3 at,glm::vec3 direction,JPH::BodyID direct={});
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
    void toggleHolster() { if (onFoot()) equipped_ = !equipped_; }
    void setAiming(bool aiming) { aiming_ = aiming && onFoot(); }
    bool aiming() const { return aiming_; }
    bool toggleCar(float reach = Cars::kReach);
    bool boatHelm(glm::dvec3& feet, std::vector<glm::mat4>& joints, bool external=false) const;
    bool hijackBoat();
    bool respawnVehicle();
    bool recoverVehicle();
    const phys::Boat* boat() const { return boats_.driven(); }
    bool boarding() const { return board_ && !board_->seated(); }
    void setDrive(const phys::DriveInput& in) { drive_ = in; }
    bool driving() const { return cars_.driving() && !boarding(); }
    bool flying() const { return planes_.flying(); }
    bool boating() const { return boats_.driven() != nullptr; }
    void setWaterTime(sea::Waves waves) { waterTime_=waves; }
    void boats(glm::dvec3 eye, float seconds, std::vector<BoatDraw>& out) const;
    const auto& wake() const { return boats_.wake(); }
    int riddenTrain() const { return riding_; }
    bool riding() const { return riding_ >= 0; }                                             
    bool board(float reach);                                                                         
    const Trains& trains() const;
    void trains(glm::dvec3 near, std::vector<TrainDraw>& out) const;
    double time() const { return time_; }                                 
    void setFlight(const phys::FlightInput& in) { planes_.setInput(in); }
    bool toggleFlightHold() { return planes_.toggleFlightHold(); }
    void toggleGear() { planes_.toggleGear(); }                  
    const phys::Aircraft* plane() const { return planes_.flown(); }                           
    const phys::Aircraft* runningJet(glm::dvec3 near, double reach) const { return planes_.runningJet(near, reach); }
    void spectatorPlanes(glm::dvec3 eye,std::vector<AircraftDraw>& out) const;
    void planes(std::vector<AircraftDraw>& out) const;
    bool patrolParked(const town::Precinct& site,int pad) const;
    const auto& policeBlips() const { return duty_.blips; }
    const auto& policeRecord() const { return duty_.record; }
    bool pursued() const { return duty_.dispatch.tracking(); }
    int patrolCount() const { return patrols_.size(); }
    police::Signals pursuitSounds() const { return patrols_.signals(); }
    void stagePatrol(int level) { patrols_.scenario(level); }
    bool flipCar() { return cars_.flip(); }                                               
    void cameraKey(CarCamera::View v);
    void setCarView(CarCamera::View v) { carCam_.select(v); }
    CarCamera::View vehicleView() const { return carCam_.view; }
    bool cameraInCabin() const;
    void inheritCameraModes(const Play& from);
    bool firstPerson() const { return unmounted() && (footFirstPerson_ || insideBuilding() || trench()); }
    static constexpr float kEyeHeight = 1.62f;                    
    bool inTaxi() const { return cars_.drivenModel() == gen::Model::Taxi; }
    std::uint64_t carId() const { return cars_.drivenId(); }                        
    float carDamage(std::uint64_t id) const { return cars_.damage(id); }
    bool onFoot() const { return unmounted() && !player_->swimming() && !descent_.active(); }
    bool swimming() const { return unmounted() && player_->swimming(); }
    const phys::Descent& descent() const { return descent_; }
    glm::vec3 airVelocity() const;
    bool unmounted() const { return player_ && !spawnPending_ && !cars_.driving() && !flying() && !boating() && !riding() && !down(); }
    bool shoot(const Camera& camera, bool held = false);
    bool armedAircraft() const;
    bool fireAircraft(weapons::AirWeapon weapon);
    bool firePayload();
    const auto& airHits() const { return airHits_; }
    std::size_t activeAirRounds() const { return airShots_.size(); }
    void trigger(bool held) { trigger_ = held; }
    void allowFlareIgnition(bool dry) { flareDry_=dry; }
    void equipRocketLauncher() { inventory_.receive(weapons::Id::Rocket); equipped_ = true; }
    void equipFlamethrower() { inventory_.receive(weapons::Id::Flame); equipped_ = true; }
    void selectWeapon(int group) { if (onFoot() && inventory_.select(group)) equipped_ = true; }
    void cycleWeapon(int direction) { if (onFoot() && inventory_.cycle(direction)) equipped_ = true; }
    const weapons::Inventory& inventory() const { return inventory_; }
    void inheritInventory(const Play& from);
    void weaponDraws(const Camera& camera, std::vector<weapons::Draw>& out, bool playing, bool external=false) const;
    weapons::Id lastWeapon() const { return shots_.count() ? shots_.last().id : weapons::Id::Pistol; }
    bool shootNearest();
    void knockPlayer(glm::vec3 vel);
    bool down() const { return doll_ != nullptr || getUp_ > 0.0f || health_ <= 0.0f; }
    float health() const { return health_; }
    float deathFade() const;
    int deaths() const { return deaths_; }
    void hurtPlayer(float damage);
    bool hitByShot(glm::vec3 from, glm::vec3 dir, float reach, float damage, weapons::Id weapon = weapons::Id::Pistol);
    int shotsFired() const { return shots_.count(); }
    bool bombReleased(int shot) const { return shots_.bomb(shot); }
    const auto& shots() const { return shots_; }
    std::vector<weapons::Fired> takeHostileShots() { return std::exchange(hostileShots_, {}); }
    void vehicles(std::vector<VehicleDraw>& out) const;
    void setTrafficDensity(int percent) { traffic_.setDensity(percent); }
    const traffic::Traffic& traffic() const { return traffic_; }
    int pedestrianCount() const { return crowd_ ? crowd_->count() : 0; }
    void setChase(bool on) { traffic_.setChase(on); }                                  
    void fences(std::vector<phys::FenceDraw>& out, std::vector<phys::FenceHole>& holes) const;
    const std::vector<fx::Particle>& particles() const { return particles_.all(); }
    auto takeGlassBreaks() { return particles_.takeGlassBreaks(); }
    static constexpr float kBlastReach = 9.0f;                                               
    static constexpr auto kWind=smoke::kWind;
    const std::vector<blast::Event>& detonations() const { return detonations_; }
    auto blasts() const { return detonations_ | std::views::transform([](const auto& e){return e.at;}); }
    int blownUp() const { return blownUp_; }
    phys::PlantBends bends() const { return bushes_.visible(focus_); }
    std::vector<glm::vec3> takeKnocks() { return fences_.takeKnocks(); }                            
    const phys::Vehicle* car() const { return cars_.driven(); }                                    
    void walkers(std::vector<int>& variants, std::vector<glm::dvec3>& feet, std::vector<glm::mat4>& joints,
                 bool indoors=true) const;
    const Residents& residents() const { return residents_; }
    static constexpr float kDriversShown = 80.0f;
    const crowd::Crowd* crowd() const { return crowd_ ? &*crowd_ : nullptr; }
    const std::vector<glm::dvec3>& hiddenCars() const { return cars_.hidden(); }
    bool body(glm::dvec3& feet, std::vector<glm::mat4>& joints, bool external=false) const;
    int outfit() const;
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
    battle::Contact& forces() { return forces_; }
    friend class battle::Contact;
    friend class battle::Field;
    friend class WorldSave;
    friend class police::Patrols;
private:
    using Cell = PlayCell;
    using ActiveInterior = play_state::ActiveInterior;
    using Climb = play_state::Climb;
    std::optional<Climb> climb_;
    void excavate(const battle::Dugout& d,bool open,bool newSite);
    void rebuildGround(Cell& c);
    bool useLadder();
    bool stepLadder();
    void offence(glm::dvec3 where,police::Dollars loss,police::Dollars disturbance=0,bool automatic=false);
    void repair(JPH::BodyID body,glm::dvec3 where,police::Dollars estimate,police::Dollars value,bool automatic);
    void damageCar(const phys::Vehicle& v,double fraction);
    void damageAircraft(const phys::Aircraft& a,double fraction);
    phys::Vehicle* carTarget(JPH::BodyID id);
    void crashCosts();
    void strikePad(const town::Precinct& site,int pad,double fraction);
    bool strikeParked(JPH::BodyID body,double fraction);
    void strikeAircraft(glm::vec3 at,float radius,JPH::BodyID direct);
    void playerFlame(glm::dvec3 start,glm::dvec3 end,double radius=.8);
    void assessCrater(glm::dvec2 at,double height,const std::vector<fire::Tree>& trees,bool newMark);
    void settleClaims();
    bool strikeFacade(grid::CellCoord cell,const gen::Placement& p,glm::dvec3 point);
    void patrolAircraft(glm::dvec3 eye,std::vector<AircraftDraw>& out) const;
    police::Duty duty_;
    fire::Scene fires_;
    std::optional<glm::dvec3> debugEye_;
    double nextHeat_=0;
    void syncGlass(Cell& cell);
    bool breakGlass(glm::dvec3 at,glm::vec3 direction,JPH::BodyID id={},float blast=0.f,const phys::Vehicle* car=nullptr,bool player=true);
    void applyRuins(Cell& cell);
    void refreshPosts(Cell& cell);
    void loadCombustibles(Cell& cell,gen::CellColliders& colliders);
    std::uint64_t fireRevision_=0;
    void advanceFireScene(double dt,glm::dvec3 focus,std::vector<fx::Source>& sources);
    void updateFires(float dt, bool spectator=false);
    void igniteNear(glm::dvec3 point, float radius, bool blast = false, bool direct = false,bool player=true);
    void closeInterior();
    void updateOutsideRoom(glm::dvec3 feet);
    void rebuildInterior(int floor);
    bool openInterior(glm::vec2 input);
    void updateInterior(const phys::PlayerInput& input);
    const gen::InteriorPlan* selectLobby(glm::dvec3 eye,float dt,float& visibility);
    void residentInjury(const Residents::Injury& injury,bool player);
    bool strikeResident(JPH::BodyID body,bool player);
    std::optional<ActiveInterior> interior_, outsideRoom_;
    using ShotPanes = std::unordered_map<std::uint64_t,std::vector<gen::BrokenPane>>;
    std::unordered_map<std::uint64_t,ShotPanes> shotPanes_;
    std::optional<gen::InteriorPlan> lobby_;
    float lobbyBlend_ = 0.f;
    void streamColliders(glm::dvec2 at, bool debug = false);
    bool loaded(glm::dvec2 at) const;
    bool fire(glm::dvec3 from, glm::vec3 dir, bool held = false);
    void addWeaponTableCollider(const weapons::Table& table);
    fx::Kind hitMaterial(JPH::BodyID id, glm::dvec3 point) const;
    void bulletHit(JPH::BodyID id,glm::vec3 point,glm::vec3 dir,const weapons::Spec& spec,bool player=false);
    void strike(glm::dvec3 from, glm::vec3 dir, const weapons::Spec& spec, bool flame, bool central);
    void resolveStrike(JPH::BodyID id, glm::dvec3 exact, glm::vec3 from, glm::vec3 dir, const weapons::Spec& spec, bool flame, bool canBreach=false);
    void updateFlares(float dt);
    void updateAirWeapons(float dt);
    void drawAirWeapons(std::vector<weapons::Draw>& out) const;
    void updateWeapons(float dt);
    void updateCrowd(glm::vec3 focus, glm::vec2 aim, const std::vector<traffic::Obstacle>& cars, float dt);
    void rocketBurst(glm::vec3 at,JPH::BodyID direct={},bool player=true);
    void incendiaryBurst(glm::dvec3 at);
    enum class Explosion { Normal, Heavy, FighterBomb };
    void blastWave(glm::dvec3 centre,Explosion kind=Explosion::Normal,bool player=true);
    void strikeArea(glm::dvec2 at,double height,float radius,bool destructive,const PreparedBlast* prepared,std::optional<double> contact={});
    void updateHealth(float dt);
    void updateFireDamage(const std::vector<fx::Source>& fires, float dt);
    void stepPlayer(const phys::PlayerInput& input);
    phys::Descent descent_;
    void stepDescent(glm::vec2 arrows);
    void eject(const phys::Aircraft& plane,glm::dvec3 door);
    void drawDescent(std::vector<weapons::Draw>& out, bool external) const;
    void updateCamera(glm::vec2 look,float dt,Camera& camera);
    void hitByCar(const std::vector<traffic::Obstacle>& moving);
    void pushBushes(const std::vector<traffic::Obstacle>& moving, const phys::Vehicle* car, float dt);
    void updateDoll(float dt);
    void explosions();                                                                
    void clearBoarding();
    void updateGraphs(glm::dvec2 at);
    void populateAround(glm::vec3 focus, const SpawnView& view, float dt);
    void updateBoarding(float dt, bool sprint);
    static void inCar(const SeatFrame& frame, const boarding::Person& p, const std::vector<glm::mat4>& pose,
                      glm::dvec3& feet, std::vector<glm::mat4>& out);
    using SittingPose = play_state::SittingPose;
    const SittingPose& sitting(int variant) const;
    void atWheel(gen::Model model, float steer, int variant, const SeatFrame& frame,
                 glm::dvec3& feet, std::vector<glm::mat4>& out) const;
    const crowd::CarInteraction* carAssault() const;
    boarding::Person boardPose(const glm::mat4& body) const;
    void boardingSkin(const boarding::Person& person, std::vector<glm::mat4>& skin) const;
    static int driverLook(int car);
    const town::Plan& plan_;
    const People* people_;
    phys::World world_;
    battle::Contact forces_{world_};
    std::unique_ptr<phys::Player> player_;
    void rememberVehicle();
    struct LastVehicle {
        enum Kind { None, Road, Air, Water } kind=None;
        JPH::BodyID body;
        gen::Model model{};
        glm::vec3 paint{};
        gen::Craft craft{};
        gen::BoatKind boat{};
        std::size_t berth=~std::size_t{};
        std::uint64_t seed{};
    } last_;
    RoadRecovery recovery_;
    Cars cars_{world_};                                      
    Planes planes_{world_, plan_};
    sea::Boats boats_{world_, plan_};
    std::optional<sea::Waves> waterTime_;
    Trains trains_{plan_.railway(),&plan_.localRail()};
    std::uint64_t steps_=0;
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
    using GraphWindow = play_state::GraphWindow;
    std::future<GraphWindow> graphPending_;
    std::optional<glm::ivec2> graphAt_;
    police::Patrols patrols_{*this};
    Residents residents_{world_,people_};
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
    play_state::ShotLog shots_;
    weapons::Inventory inventory_;
    weapons::Supply supplies_ = weapons::supplies(plan_);
    std::optional<weapons::Starter> starter_;
    struct Rocket { glm::dvec3 at; glm::vec3 dir; float remaining; };
    std::vector<Rocket> rockets_;
    std::vector<weapons::Flare> flares_;
    bool flareDry_=true;
    struct AirShot { weapons::AirRound flight; JPH::BodyID source; };
    std::vector<AirShot> airShots_;
    weapons::AirBuildings airBuildings_{plan_};
    std::vector<weapons::AirHit> airHits_;
    struct FirePatch { glm::dvec3 at; double start,end; };
    std::vector<FirePatch> firePatches_;
    float missileCooldown_ = 0, cannonCooldown_ = 0;
    bool leftRail_ = true;
    std::vector<weapons::Fired> hostileShots_;
    bool trigger_ = false;
    float barrelAngle_ = 0.0f;
    std::optional<boarding::Sequence> board_;                                          
    bool boardingStarted_ = false;
    int outfit_ = 0, jacked_ = -1;
    std::optional<anim::Animator> jackedAnim_;
    mutable std::vector<SittingPose> sitting_;
    phys::CrashKicks kicks_;
    std::unordered_map<std::uint64_t, Cell> cells_;
    std::mutex doneMutex_;
    std::vector<gen::CellColliders> done_;                                           
    Workers workers_{1};                                                                  
};
