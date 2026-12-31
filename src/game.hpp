                                                                                            
                                                                                                 
#pragma once

#include "missions/director.hpp"
#include "missions/givers.hpp"
#include "camera.hpp"
#include "air_travel.hpp"
#include "armoury_menu.hpp"
#include "armoury_visit.hpp"
#include "ticket_menu.hpp"
#include "campaign.hpp"
#include "save_game.hpp"
#include "replay_tape.hpp"
#include "facade_fire.hpp"
#include "hud.hpp"
#include "interior_ui.hpp"
#include "world_map.hpp"
#include "minimap_range.hpp"
#include "trophy_draw.hpp"
#include "people.hpp"
#include "play.hpp"
#include "renderer.hpp"
#include "world.hpp"
#include "region_cache.hpp"

#include <SDL3/SDL.h>

#include <cstdint>
#include <filesystem>
#include <future>
#include <vector>

struct Game {
    std::uint32_t seed;
    World world;
    // A transfer can prepare the next simulation while this one is still
    // drawing. Both own the same immutable rigs until the handoff completes.
    std::shared_future<People> characters;
    const People& people;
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
    ArmouryMenu shop;
    std::optional<weapons::shop::Visit> visit;
    bool useKey(TicketMenu& tickets,bool hijack) {
        if (play.boating() && hijack) play.hijackBoat();
        else if (shop.show(play)) return true;
        else if (play.atTicketMachine() || play.atAirTicket()) {
            tickets.show(world.plan(),play.atAirTicket(),play.travelPosition());
            return true;
        } else interact();
        return false;
    }
    Game(const town::RegionFrame& frame, int threads, std::shared_future<People> roster, RegionCache& regions,
         const std::filesystem::path& directory)
        : seed(std::uint32_t(frame.worldSeed)), world(regions.get(frame),threads),
          characters(std::move(roster)), people(characters.get()), play(world.plan(), &people),
          missions(world.plan(), directory.empty() ? std::filesystem::path{} : saves::location(directory, world.plan()).file,
                   directory.empty() ? std::filesystem::path{} : legacyMissions()),
          map(world.plan(),&regions) {}

    void toggleMap(glm::dvec2 at, bool free) {
        const auto* tile = world.plan().metro().tile(town::layoutAt(at));
        const double span = (free || play.flying()) && tile ? world.plan().metro().metros()[tile->metro].radius * 1.9 : 2500.0;
        map.toggle(at, span);
    }
    Game(const town::RegionFrame& frame, int threads, town::Showcase showcase, std::shared_future<People> roster)
        : seed(std::uint32_t(frame.worldSeed)), world(frame, threads, showcase),
          characters(std::move(roster)), people(characters.get()),
          play(world.plan(), &people), missions(world.plan(), {}), map(world.plan()) {}

    void teleport(glm::dvec2 at, Camera& camera, bool free) {
        if (save) save->visit(at);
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
    bool arrive(int station, Camera& camera, bool airport=false) {
        const auto target=town::travel::arrival(world.plan(),station,airport);
        if (!target) return false;
        if (save) save->visit({target->at.x,target->at.z});
        if (!play.spawnAtStation(station,airport)) return false;
        givers.stopTalk();
        camera.place(target->at+glm::dvec3(0,1.65,0));
        camera.yaw=target->yaw();
        return true;
    }

    static std::filesystem::path legacyMissions() {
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
        if (preview_ >= 0 && play.onFoot()) {
            play.seatDriver(missions.missions()[std::size_t(preview_)].kind == missions::Kind::Fare);
            missions.start(preview_,driver());
            preview_ = -1;
        }
        missions::Status s;
        s.at = at();
        s.vehicle = driver();
        s.wrecked = play.driving() && play.carDamage(play.carId()) >= 1.0f;
        s.caught = play.traffic().caught();
        missions.update(s,dt);
        const missions::Run* r = missions.run();                                        
        play.setChase(r && r->carrying() && r->mission().condition == missions::Condition::Chaser);
        const float speed = dt > 0.0f ? float(glm::length(s.at - last_) / double(dt)) : 0.0f;
        last_ = s.at;
        const bool present = play.onFoot() || (s.vehicle && (!play.flying() || play.plane()->onGround()));
        if (present) givers.update(missions, world.plan(), s.at, speed, bool(s.vehicle), dt, play.inTaxi());
        else givers.stopTalk();
        if (const int f = missions.nextFare(); !missions.run() && s.vehicle && play.inTaxi() && f >= 0 && speed < 2.0f &&
                 glm::length(missions.missions()[std::size_t(f)].start - s.at) < missions::Director::kFareReach)
            missions.start(f, s.vehicle);
        glm::dvec3 eye{}, target{};
        const bool bike = play.vehicleView()==CarCamera::View::FirstPerson && play.driving() &&
                          gen::isBike(play.car()->spec().model);
        camera.fovY = givers.shot(eye, target) ? glm::radians(32.f) : bike ? CarCamera::kBikeFov : glm::radians(60.f);
        if (givers.talking() >= 0) camera.pos = glm::vec3(eye), camera.lookAt(glm::vec3(target));
    }
                                                                   
    void interact() {
        if (accept()) return;
        if (play.descent().active() || play.flying()) { play.toggleCar(); return; }
        if (play.buySandwich()) sandwichUntil_=ImGui::GetTime()+1.6;
        else if (!lift.show(play) && !play.toggleInterior()) play.toggleCar();
    }

    missions::Seat driver() const {
        if (play.driving()) return play.car()->id().GetIndexAndSequenceNumber();
        if (play.flying()) return play.plane()->id().GetIndexAndSequenceNumber();
        if (play.boating()) return play.boat()->id().GetIndexAndSequenceNumber();
        return {};
    }

    bool accept() {
        const int id = givers.talking();
        givers.stopTalk();
        return id >= 0 && missions.start(id,driver());
    }

                                                                                                
    bool begin(int id) {
        if (id < 0 || id >= int(missions.missions().size()) || missions.progress().passed(seed,id)) return false;
        preview_ = id;
        const missions::Mission& m = missions.missions()[std::size_t(id)];
        const auto p = m.points.front();
        auto direction = m.facing;
        double best = 1.e9;
        const auto nearby = world.plan().roadsNear(p-15.,p+15.);
        for (const auto& ref : nearby.roads) {
            const auto& pts = ref.road->pts;
            for (std::size_t k=1;k<pts.size();++k) {
                const double gap = town::segmentDistance(p,pts[k-1],pts[k]);
                if (gap>=best || glm::distance(pts[k-1],pts[k])<.01) continue;
                best = gap;
                direction = glm::normalize(pts[k]-pts[k-1]);
                if (glm::distance(p,pts[k])>glm::distance(p,pts[k-1])) direction = -direction;
            }
        }
        play.spawn(p-12.*direction,float(std::atan2(direction.x,-direction.y)));
        return true;
    }
                                                                                             
                                                                                             
    void overlay(const Camera& cam, bool free = false) {
        const auto colour = [&](int id) { return missions::seriesColour(missions.missions()[std::size_t(id)].series); };
        const auto eye = cam.precisePosition();
        const glm::dvec2 here = free ? glm::dvec2(eye.x, eye.z) : at();
        std::vector<missions::Blip> blips = missions.blips(here, bool(driver()));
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
        if (map.open()) return map.draw(here, {std::sin(cam.yaw), -std::cos(cam.yaw)}, blips,
                                        battle.mapUnits(here),battle.sites(),play.policeBlips());
        if (!free && givers.talking() >= 0) return hud::offer(colour(givers.talking()), bool(driver()));
        const bool metro = world.plan().metro().tile(town::layoutAt(here)) != nullptr;
        const bool airborne = free || play.flying() || play.descent().active();
        const float want = airborne ? hud::flightRange(velocity, metro) :
                           play.driving() ? (metro ? 650.f : 450.f) : 200.f;
        miniRange_ = hud::smoothRange(miniRange_, want, dt);
        const auto mini = [&](ImDrawList* dl, ImVec2 c, float r) {
            map.mini(dl,c,r,here,cam.yaw,miniRange_,battle.miniUnits(here),play.policeBlips());
        };
        if (free) return hud::draw(cam, here, cam.pos.y, blips, missions.run(), missions.percent(), mini, miniRange_);
        hud::draw(cam, at(), play.focus().y, blips, missions.run(), missions.percent(), mini, miniRange_);
        hud::wanted(play.policeRecord().wanted(),play.pursued());
        hud::health(play.health(), play.deathFade());
        if (play.inSandwichShop(true)) hud::sandwich(play.health(),ImGui::GetTime()<sandwichUntil_);
        lift.draw(play);
        if (play.onFoot() && !shop.open()) hud::weapon(play.inventory());
        shop.draw(play);
        if (const auto* job=missions.run(); job && play.driving() &&
            job->mission().condition==missions::Condition::KeepCar)
            hud::damage(play.carDamage(play.carId()));
        if (const auto* a=play.plane()) {
            const float bottom=hud::flight(glm::length(a->velocity())*3.6f,a->altitude(),a->power(),
                                           a->heli() ? -1.f : a->gear(),a->flightHold());
            if (play.armedAircraft()) hud::airWeapons(cam,a->forward(),play.cameraInCabin(),a->heli(),bottom);
        }
        if (play.descent().active()) {
            const auto& d=play.descent();
            const auto& land=world.plan().island();
            const auto h=std::max(land.ground(here),land.inlandWaterLevel(here).value_or(0.));
            using P=phys::Descent::Phase;
            const auto hint=d.phase==P::Queued ? "Deploying after tumble" :
                            d.phase==P::Opening ? "Opening    F  Cut away" :
                            d.phase==P::Gliding ? "F  Cut away" :
                            d.phase==P::Cut ? "Chute released" : "F  Deploy parachute";
            const glm::vec3 wind(Play::kWind.x,0.f,Play::kWind.y);
            hud::parachute(hint,std::max(0.,play.focus().y-h),glm::length(velocity-wind)*3.6f);
        }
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
    int preview_ = -1;
    int freeFrame_ = -2;
    glm::dvec2 freePosition_{};
    float miniRange_ = 200.0f;                                              
};

                                                                                            
                                  
inline bool collectCharacters(Game& game, bool playing, bool watch, std::vector<int>& variants,
                              std::vector<glm::dvec3>& positions, std::vector<glm::mat4>& joints) {
    glm::dvec3 feet;
    const bool shown=playing && !watch && game.givers.talking()<0 && game.play.body(feet,joints);
    if (shown) {
        positions.push_back(feet);
        variants.push_back(game.play.outfit());
    }
    game.play.walkers(variants, positions, joints, playing);
    game.battle.drawPeople(game.people,variants,positions,joints);
    if (playing) game.givers.draws(variants, positions, joints);
    return shown;
}

inline void gatherScene(Game& g,bool playing,const Camera& camera,float seconds,float dt,replay::Frame& draw) {
    g.world.applyDamage(g.play.fires().takeUpdates());
    fire::facadeLights(draw.facades,g.play.fires(),camera.precisePosition());
    g.play.vehicles(draw.cars);
    if (playing) g.play.planes(draw.planes);
    else g.play.spectatorPlanes(camera.precisePosition(),draw.planes);
    g.battle.drawPlanes(draw.planes);
    g.play.trains(camera.precisePosition(),draw.trains);
    g.play.boats(camera.precisePosition(), seconds, draw.boats);
    g.play.weaponDraws(camera, draw.weapons, playing);
    g.battle.incoming(draw.weapons,camera.precisePosition());
    draw.wake=g.play.wake();
    if (playing && g.play.swimming()) {
        auto& wake=draw.wake;
        const auto swimmer=g.play.drawnFeet();
        if (wake.size()>=kWakeSamples) wake.erase(wake.begin());
        const float yaw=g.play.yaw();
        wake.push_back({{swimmer.x,swimmer.z},{std::sin(yaw),-std::cos(yaw)},seconds,
                        -glm::smoothstep(.45f,phys::Player::kFastSwimSpeed,g.play.speed())});
    }
    const auto* room=playing ? g.play.interior() : nullptr;
    float visible=room ? 1.f : 0.f;
    const int floor=room ? g.play.interiorFloor() : -1;
    if (playing && !room) room=g.play.lobby(camera.precisePosition(),dt,visible);
    draw.room.capture(room,floor,visible);
    if (playing) draw.bends=g.play.bends();
    draw.particles=g.play.particles();
    draw.smoke=g.play.smokeSources();
    draw.smokeTime=g.play.fires().seconds();
    smoke::append(draw.particles,draw.smoke,camera.precisePosition(),draw.smokeTime);
    if (playing) g.play.fences(draw.panels, draw.holes);
}

inline void feedRenderer(Renderer& r,Game& g,bool playing,const Camera& camera,replay::Frame& draw) {
    r.setFacades(draw.facades);
    r.setVehicles(draw.cars, draw.planes, draw.trains, draw.boats, draw.weapons, g.play.weaponTables(), camera.precisePosition());
    r.setMilitary(g.battle.hardware(),camera.precisePosition());
    r.setBoatWake(draw.wake);
    r.setInterior(draw.room.plan.get(),draw.room.floor,draw.room.visibility);
    r.setHealthGrade(playing ? g.play.health() : 1.0f, playing ? g.play.deathFade() : 0.0f);
    r.setHiddenCars(g.play.hiddenCars());
    r.setBends(draw.bends);
    r.setParticles(draw.particles, draw.smokeTime);
    draw.particles.resize(g.play.particles().size());
    r.setFences(draw.panels, draw.holes);
    r.setMarkers(playing && g.givers.talking()<0 ? g.missions.markers(g.at(), bool(g.driver())) : std::vector<missions::Marker>{});
    r.setCharacters(draw.variants,draw.feet,draw.joints,camera.precisePosition());
}

inline double toggleDayNightOrFlip(Play& play, bool playing, double clock) {
    if (playing && play.flipCar()) return clock;
    return dayclock::toggleDayNight(clock);
}
