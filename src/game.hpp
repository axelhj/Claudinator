                                                                                            
                                                                                                 
#pragma once

#include "missions/director.hpp"
#include "missions/givers.hpp"
#include "camera.hpp"
#include "campaign.hpp"
#include "save_game.hpp"
#include "replay_tape.hpp"
#include "hud.hpp"
#include "interior_ui.hpp"
#include "map_view.hpp"
#include "minimap_range.hpp"
#include "trophy_draw.hpp"
#include "people.hpp"
#include "play.hpp"
#include "renderer.hpp"
#include "world.hpp"

#include <SDL3/SDL.h>

#include <cstdint>
#include <filesystem>
#include <future>
#include <vector>

struct Game {
    std::uint32_t seed;
    World world;
    People people;
    Play play;
    missions::Director missions;
    missions::Givers givers{people};
    battle::Campaign battle{world.plan()};
    std::unique_ptr<WorldSave> save;
    MapView map;
    double initialClock(double requested,bool overrideTime) const {
        return !overrideTime && save ? save->daylight().value_or(requested) : requested;
    }
    LiftPanel lift;
    Game(const town::RegionFrame& frame, int threads, std::future<People> characters, bool profile)
        : seed(std::uint32_t(frame.worldSeed)), world(frame, threads, true, profile), people(characters.get()), play(world.plan(), &people), missions(world.plan(), progressFile()),
          map(world.plan()) {}

    void toggleMap(glm::dvec2 at, bool free) {
        const auto* tile = world.plan().metro().tile(town::layoutAt(at));
        const double span = (free || play.flying()) && tile ? world.plan().metro().metros()[tile->metro].radius * 1.9 : 2500.0;
        map.toggle(at, span);
    }
    Game(const town::RegionFrame& frame, int threads, town::Showcase showcase)
        : seed(std::uint32_t(frame.worldSeed)), world(frame, threads, showcase), people(seed),
          play(world.plan(), &people), missions(world.plan(), {}), map(world.plan()) {}

    void teleport(glm::dvec2 at, Camera& camera, bool free) {
        if (free) {
            const auto eye = camera.precisePosition();
            const auto& land = world.island();
            const auto surface = [&](glm::dvec2 p) {
                return std::max({0.0, land.ground(p), land.inlandWaterLevel(p).value_or(0.0)});
            };
            const double clearance = std::max(2.0, eye.y - surface({eye.x, eye.z}));
            camera.place({at.x, surface(at) + clearance, at.y});
            return;
        }
        givers.stopTalk();
        play.teleport(at, camera);
    }

    int mainStation() const { return world.plan().railway().mainStation(world.plan().towns()); }
    void arrive(int station, Camera& camera) {
        if (!play.spawnAtStation(station) || play.spawned()) return;
        const auto& rail = world.plan().railway();
        const auto& stop = rail.stations[std::size_t(station)];
        const auto platform = rail.platform(stop, stop.side);
        camera.place(platform.arrival + glm::dvec3(0, 1.65, 0));
        const glm::dvec2 along = rail.dir(stop.s);
        camera.yaw = float(std::atan2(along.x, -along.y));
    }

    static std::filesystem::path progressFile() {
        const char* base = SDL_GetBasePath();
        return std::filesystem::path(base ? base : "") / "missions.txt";
    }
    glm::dvec2 at() const { return {play.focus().x, play.focus().z}; }                             
                                                                                           
                                         
    void updateMissions(float dt, Camera& camera) {
        if (play.deaths() > deaths_) {
            deaths_ = play.deaths();
            blownUp_ = play.blownUp();
            respawn_ = 0.0f;
            missions.fail(missions::Fail::Died);
            givers.stopTalk();
        }
        if (play.health() <= 0.0f) return;
        blownUp(dt);
        missions::Status s;
        s.at = at();
                                                                                     
        if (!missions.run()) kept_ = Cars::kNone;
        s.driving = play.driving() && (kept_ == Cars::kNone || play.carId() == kept_);
        s.wrecked = kept_ != Cars::kNone && play.carDamage(kept_) >= 1.0f;
        s.caught = play.traffic().caught();
        s.taxi = play.inTaxi();
        missions.update(s, dt);
        if (const missions::Run* r = missions.run();
            r && r->carrying() && r->mission().condition == missions::Condition::KeepCar && kept_ == Cars::kNone)
            kept_ = play.carId();
        const missions::Run* r = missions.run();                                        
        play.setChase(r && r->carrying() && r->mission().condition == missions::Condition::Chaser);
        const float speed = dt > 0.0f ? float(glm::length(s.at - last_) / double(dt)) : 0.0f;
        last_ = s.at;
        givers.update(missions, world.plan(), s.at, speed, play.driving(), dt, play.inTaxi());
                                                           
        if (const int f = missions.nextFare(); !missions.run() && play.inTaxi() && f >= 0 && speed < 2.0f &&
                                               glm::length(missions.missions()[std::size_t(f)].start - s.at) < missions::Director::kFareReach)
            missions.start(f);
        glm::dvec3 eye, target;
        const bool bike = play.vehicleView()==CarCamera::View::FirstPerson && play.driving() &&
                          gen::isBike(play.car()->spec().model);
        camera.fovY = givers.shot(eye, target) ? glm::radians(32.f) : bike ? CarCamera::kBikeFov : glm::radians(60.f);
        if (givers.talking() >= 0) camera.pos = glm::vec3(eye), camera.lookAt(glm::vec3(target));
    }
                                                                   
    void interact() {
        if (play.descent().active() || play.flying()) { play.toggleCar(); return; }
        if (accept()) return;
        if (play.buySandwich()) sandwichUntil_=ImGui::GetTime()+1.6;
        else if (!lift.show(play) && !play.toggleInterior()) play.toggleCar();
    }

    bool accept() {
        const int id = givers.talking();
        givers.stopTalk();
        return id >= 0 && missions.start(id);
    }

                                                                                                
    bool begin(int id) {
        if (!missions.start(id)) return false;
        const missions::Mission& m = missions.missions()[std::size_t(id)];
        const glm::dvec2 p = m.points[0], d = glm::normalize(p - m.start), at = p - d * 12.0;
        play.spawn({float(at.x), float(at.y)}, float(std::atan2(d.x, -d.y)));
        return true;
    }
                                                                                             
                                                                                             
    void overlay(const Camera& cam, bool free = false) {
        const auto colour = [&](int id) { return missions::seriesColour(missions.missions()[std::size_t(id)].series); };
        const auto eye = cam.precisePosition();
        const glm::dvec2 here = free ? glm::dvec2(eye.x, eye.z) : at();
        std::vector<missions::Blip> blips = missions.blips(here, play.inTaxi());
        const town::Airfield* base = nullptr;
        double baseDistance = 1e30;
        for (const auto& field : world.plan().airfields()) {
            if (!field.military) continue;
            const auto delta = field.gate() - here;
            const double distance = glm::dot(delta, delta);
            if (distance < baseDistance) base = &field, baseDistance = distance;
        }
        if (base) blips.insert(blips.begin(), {base->gate(), hud::kAirbaseBlack, false, true});
        if (!free)
            if (const auto c = play.traffic().chaser()) blips.push_back({glm::dvec2(*c), glm::vec3(0.95f), false});
        const float dt = ImGui::GetIO().DeltaTime;
        glm::vec3 velocity = free ? glm::vec3(0.f) : play.airVelocity();
        if (free) {
            const int frame = ImGui::GetFrameCount();
            if (frame == freeFrame_ + 1 && dt > 0.f) {
                const auto v = (here - freePosition_) / double(dt);
                velocity = {float(v.x), 0.f, float(v.y)};
            }
            freePosition_ = here;
            freeFrame_ = frame;
        }
        if (map.open()) return map.draw(here, {std::sin(cam.yaw), -std::cos(cam.yaw)}, blips, battle.mapUnits(here),battle.sites());
        if (!free && givers.talking() >= 0) return hud::offer(colour(givers.talking()));
        const bool metro = world.plan().metro().tile(town::layoutAt(here)) != nullptr;
        const bool airborne = free || play.flying() || play.descent().active();
        const float want = airborne ? hud::flightRange(velocity, metro) :
                           play.driving() ? (metro ? 650.f : 450.f) : 200.f;
        miniRange_ = hud::smoothRange(miniRange_, want, dt);
        const auto mini = [&](ImDrawList* dl, ImVec2 c, float r) {
            map.mini(dl,c,r,here,cam.yaw,miniRange_,battle.miniUnits(here));
        };
        if (free) return hud::draw(cam, here, cam.pos.y, blips, missions.run(), missions.percent(), mini, miniRange_);
        hud::draw(cam, at(), play.focus().y, blips, missions.run(), missions.percent(), mini, miniRange_);
        hud::health(play.health(), play.deathFade());
        if (play.inSandwichShop(true)) hud::sandwich(play.health(),ImGui::GetTime()<sandwichUntil_);
        lift.draw(play);
        if (play.onFoot()) hud::weapon(play.inventory());
        if (kept_ != Cars::kNone) hud::damage(play.carDamage(kept_));
        if (const phys::Aircraft* a = play.plane())
            hud::flight(glm::length(a->velocity()) * 3.6f, a->altitude(), a->power(), a->heli() ? -1.0f : a->gear(), a->flightHold());
        if (play.descent().active()) {
            const auto& d=play.descent();
            const auto& land=world.plan().island();
            const auto h=std::max(land.ground(here),land.inlandWaterLevel(here).value_or(0.));
            using P=phys::Descent::Phase;
            const auto hint=d.phase==P::Queued ? "Deploying after tumble" :
                            d.phase==P::Opening ? "Opening    F  Cut away" :
                            d.phase==P::Gliding ? "Arrows  Steer / dive / flare    F  Cut away" :
                            d.phase==P::Cut ? "Freefall    Chute released" : "F  Deploy parachute";
            hud::parachute(hint,std::max(0.,play.focus().y-h));
        } else if (const auto* a=play.plane(); a && !a->onGround() && !a->crashed() && a->altitude()>.8f) {
            if (a->craft()==gen::Craft::Fighter) hud::parachute("F  Eject");
            if (a->craft()==gen::Craft::Jet) hud::parachute("F  Jump with parachute");
        }
        if (play.armedAircraft()) hud::airWeapons(cam, play.plane()->forward(), play.cameraInCabin(), play.plane()->heli());
        if (missions.outcome().id >= 0) hud::outcome(missions.outcome(), colour(missions.outcome().id));
        hud::award(missions.trophyAge());
    }

    static constexpr float kRespawnAfter = 3.5f;                                              

private:
                                                                                             
                                     
    void blownUp(float dt) {
        if (play.blownUp() > blownUp_ && missions.run()) {
            const missions::Mission& m = missions.run()->mission();
            respawn_ = kRespawnAfter;
            respawnAt_ = m.start;
            respawnYaw_ = float(std::atan2(m.facing.x, -m.facing.y));
            missions.fail(missions::Fail::BlewUp);
        }
        blownUp_ = play.blownUp();
        if (respawn_ > 0.0f && (respawn_ -= dt) <= 0.0f) play.spawn(respawnAt_, respawnYaw_);
    }

    double sandwichUntil_=0.;
    int blownUp_ = 0, deaths_ = 0;
    float respawn_ = 0.0f, respawnYaw_ = 0.0f;
    glm::dvec2 respawnAt_{0.0};
    glm::dvec2 last_{0.0};
    std::uint64_t kept_ = Cars::kNone;                                           
    int freeFrame_ = -2;
    glm::dvec2 freePosition_{};
    float miniRange_ = 200.0f;                                              
};

                                                                                            
                                  
inline void collectCharacters(Game& game, bool playing, bool watch, std::vector<int>& variants,
                              std::vector<glm::dvec3>& positions, std::vector<glm::mat4>& joints) {
    glm::dvec3 feet;
    if (playing && !watch && game.givers.talking() < 0 && game.play.body(feet, joints)) {
        positions.push_back(feet);
        variants.push_back(0);
    }
    game.play.walkers(variants, positions, joints);
    game.battle.drawPeople(game.people,variants,positions,joints);
    if (playing) game.givers.draws(variants, positions, joints);
}

inline void feedRenderer(Renderer& r, Game& g, bool playing, const Camera& camera, float seconds, float dt,
                         replay::Frame& draw) {
    g.world.applyDamage(g.play.fires().takeUpdates());
    g.play.vehicles(draw.cars);
    if (playing) g.play.planes(draw.planes);
    else g.play.spectatorPlanes(camera.precisePosition(),draw.planes);
    g.battle.drawPlanes(draw.planes);
    g.play.trains(glm::dvec3(g.at().x, 0.0, g.at().y), draw.trains);
    g.play.boats(camera.precisePosition(), seconds, draw.boats);
    g.play.weaponDraws(camera, draw.weapons, playing);
    g.battle.incoming(draw.weapons,camera.precisePosition());
    r.setVehicles(draw.cars, draw.planes, draw.trains, draw.boats, draw.weapons, g.play.weaponTables(), camera.precisePosition());
    r.setMilitary(g.battle.hardware(),camera.precisePosition());
    if (playing && g.play.swimming()) {
        auto wake=g.play.wake();
        const auto swimmer=g.play.drawnFeet();
        // A negative strength selects the narrow, short wake of a swimmer.
        if (wake.size()>=kWakeSamples) wake.erase(wake.begin());
        const float yaw=g.play.yaw();
        wake.push_back({{swimmer.x,swimmer.z},{std::sin(yaw),-std::cos(yaw)},seconds,
                        -glm::smoothstep(.45f,phys::Player::kFastSwimSpeed,g.play.speed())});
        r.setBoatWake(wake);
    } else r.setBoatWake(g.play.wake());
    float visible=0.f;
    if (playing && !g.play.interior()) {
        auto lobby=g.play.lobby(camera.precisePosition(), dt, visible);
        r.setInterior(lobby,-1,visible);
    } else r.setInterior(playing ? g.play.interior() : nullptr, g.play.interiorFloor());
    r.setHealthGrade(playing ? g.play.health() : 1.0f, playing ? g.play.deathFade() : 0.0f);
    r.setHiddenCars(g.play.hiddenCars());
    r.setBends(playing ? g.play.bends() : std::vector<phys::BushBend>{});
    draw.particles=g.play.particles();
    draw.smoke=g.play.smokeSources();
    draw.smokeTime=g.play.fires().seconds();
    smoke::append(draw.particles,draw.smoke,camera.precisePosition(),draw.smokeTime);
    r.setParticles(draw.particles);
    draw.particles.resize(g.play.particles().size());
    if (playing) g.play.fences(draw.panels, draw.holes);
    r.setFences(draw.panels, draw.holes);
    r.setMarkers(playing ? g.missions.markers(g.at(), g.play.inTaxi()) : std::vector<missions::Marker>{});
}

inline double toggleDayNightOrFlip(Play& play, bool playing, double clock) {
    if (playing && play.flipCar()) return clock;
    return dayclock::toggleDayNight(clock);
}
