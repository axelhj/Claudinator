// What one seed makes (app only): the world streamed round the camera, its people, the game
// (play.hpp) and its missions (missions/director.hpp; progress in missions.txt next to the exe).
#pragma once

#include "missions/director.hpp"
#include "missions/givers.hpp"
#include "camera.hpp"
#include "hud.hpp"
#include "interior_ui.hpp"
#include "map_view.hpp"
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
    MapView map;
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
    glm::dvec2 at() const { return {play.focus().x, play.focus().z}; }  // the player, or their car
    // After play.update: what happened to the player this frame; a talking giver takes the
    // camera (a narrow lens, half-body).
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
        // A kept-car delivery: the car driven at the pick-up is the one that counts.
        if (!missions.run()) kept_ = Cars::kNone;
        s.driving = play.driving() && (kept_ == Cars::kNone || play.carId() == kept_);
        s.wrecked = kept_ != Cars::kNone && play.carDamage(kept_) >= 1.0f;
        s.caught = play.traffic().caught();
        s.taxi = play.inTaxi();
        missions.update(s, dt);
        if (const missions::Run* r = missions.run();
            r && r->carrying() && r->mission().condition == missions::Condition::KeepCar && kept_ == Cars::kNone)
            kept_ = play.carId();
        const missions::Run* r = missions.run();  // a chaser once the package is aboard
        play.setChase(r && r->carrying() && r->mission().condition == missions::Condition::Chaser);
        const float speed = dt > 0.0f ? float(glm::length(s.at - last_) / double(dt)) : 0.0f;
        last_ = s.at;
        givers.update(missions, world.plan(), s.at, speed, play.driving(), dt, play.inTaxi());
        // A taxi pulling up at the next fare: they get in.
        if (const int f = missions.nextFare(); !missions.run() && play.inTaxi() && f >= 0 && speed < 2.0f &&
                                               glm::length(missions.missions()[std::size_t(f)].start - s.at) < missions::Director::kFareReach)
            missions.start(f);
        glm::dvec3 eye, target;
        camera.fovY = glm::radians(givers.shot(eye, target) ? 32.0f : 60.0f);
        if (givers.talking() >= 0) camera.pos = glm::vec3(eye), camera.lookAt(glm::vec3(target));
    }
    // E while a giver talks: takes the job. False if nobody talks.
    void interact() {
        if (!accept() && !lift.show(play) && !play.toggleInterior()) play.toggleCar();
    }

    bool accept() {
        const int id = givers.talking();
        givers.stopTalk();
        return id >= 0 && missions.start(id);
    }

    // Starts mission `id` with the player 12 m short of its first point, facing it (--mission).
    bool begin(int id) {
        if (!missions.start(id)) return false;
        const missions::Mission& m = missions.missions()[std::size_t(id)];
        const glm::dvec2 p = m.points[0], d = glm::normalize(p - m.start), at = p - d * 12.0;
        play.spawn({float(at.x), float(at.y)}, float(std::atan2(d.x, -d.y)));
        return true;
    }
    // The HUD while playing: the map if open, a talking giver's offer, or the compass, timer
    // and outcome. Flying the free camera (`free`): the map or the compass's, at the camera.
    void overlay(const Camera& cam, bool free = false) {
        const auto colour = [&](int id) { return missions::seriesColour(missions.missions()[std::size_t(id)].series); };
        const glm::dvec2 here = free ? glm::dvec2(cam.pos.x, cam.pos.z) : at();
        std::vector<missions::Blip> blips = missions.blips(here, play.inTaxi());
        const town::Airfield* base = nullptr;
        double baseDistance = 1e30;
        for (const auto& field : world.plan().airfields()) {
            if (!field.military) continue;
            const auto delta = field.gate() - here;
            const double distance = glm::dot(delta, delta);
            if (distance < baseDistance) base = &field, baseDistance = distance;
        }
        if (base) blips.insert(blips.begin(), {base->gate(), hud::kAirbaseBlue, false, true});
        if (!free)
            if (const auto c = play.traffic().chaser()) blips.push_back({glm::dvec2(*c), glm::vec3(0.95f), false});
        if (map.open()) return map.draw(here, {std::sin(cam.yaw), -std::cos(cam.yaw)}, blips, miniRange_);
        const auto* district = world.plan().metro().tile(town::layoutAt(here));
        const float flyingRange = district ? 9000.0f : 5000.0f;
        if (free) {
            miniRange_ += (flyingRange - miniRange_) * std::min(1.0f, ImGui::GetIO().DeltaTime * 1.5f);
            const auto mini = [&](ImDrawList* dl, ImVec2 c, float r) { map.mini(dl, c, r, here, cam.yaw, miniRange_); };
            return hud::draw(cam, here, cam.pos.y, blips, missions.run(), missions.percent(), mini, miniRange_);
        }
        if (givers.talking() >= 0) return hud::offer(colour(givers.talking()));
        // The compass's map: eases to the range for walking, driving or flying.
        const float want = play.flying() ? flyingRange : play.driving() ? (district ? 650.0f : 450.0f) : 200.0f;
        miniRange_ += (want - miniRange_) * std::min(1.0f, ImGui::GetIO().DeltaTime * 1.5f);
        const auto mini = [&](ImDrawList* dl, ImVec2 c, float r) { map.mini(dl, c, r, at(), cam.yaw, miniRange_); };
        hud::draw(cam, at(), play.focus().y, blips, missions.run(), missions.percent(), mini, miniRange_);
        hud::health(play.health(), play.deathFade());
        lift.draw(play);
        if (play.onFoot()) hud::weapon(play.inventory());
        if (kept_ != Cars::kNone) hud::damage(play.carDamage(kept_));
        if (const phys::Aircraft* a = play.plane())
            hud::flight(glm::length(a->velocity()) * 3.6f, a->altitude(), a->power(), a->heli() ? -1.0f : a->gear());
        if (missions.outcome().id >= 0) hud::outcome(missions.outcome(), colour(missions.outcome().id));
        hud::award(missions.trophyAge());
    }

    static constexpr float kRespawnAfter = 3.5f;  // s after the player's car blew up in a run

private:
    // The player's car blew up: an active run fails, and a moment later they are back at its
    // start, facing the carriageway.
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

    int blownUp_ = 0, deaths_ = 0;
    float respawn_ = 0.0f, respawnYaw_ = 0.0f;
    glm::dvec2 respawnAt_{0.0};
    glm::dvec2 last_{0.0};
    std::uint64_t kept_ = Cars::kNone;  // a kept-car delivery's car, once loaded
    float miniRange_ = 200.0f;          // m to the rim of the compass's map
};

// Hands the renderer this frame's driven and knocked cars, fence panels and mission markers
// (nothing of play while flying).
inline void feedRenderer(Renderer& r, const Game& g, bool playing, const Camera& camera, float seconds) {
    std::vector<VehicleDraw> cars;
    std::vector<AircraftDraw> planes;
    std::vector<TrainDraw> trains;
    if (playing) g.play.vehicles(cars), g.play.planes(planes);
    g.play.trains().draws(glm::dvec3(g.at().x, 0.0, g.at().y), 3000.0, trains);
    std::vector<BoatDraw> boats;
    g.play.boats(camera.precisePosition(), seconds, boats);
    std::vector<weapons::Draw> weapons;
    g.play.weaponDraws(camera, weapons, playing);
    r.setVehicles(cars, planes, trains, boats, weapons, g.play.weaponTables());
    r.setBoatWake(g.play.wake());
    r.setInterior(playing ? g.play.interior() : nullptr, g.play.interiorFloor());
    r.setHealthGrade(playing ? g.play.health() : 1.0f, playing ? g.play.deathFade() : 0.0f);
    r.setHiddenCars(playing ? g.play.hiddenCars() : std::vector<glm::dvec3>{});
    r.setBends(playing ? g.play.bends() : std::vector<phys::BushBend>{});
    r.setParticles(playing ? g.play.particles() : std::vector<fx::Particle>{});
    std::vector<phys::FenceDraw> panels;
    std::vector<phys::FenceHole> holes;
    if (playing) g.play.fences(panels, holes);
    r.setFences(panels, holes);
    r.setMarkers(playing ? g.missions.markers(g.at(), g.play.inTaxi()) : std::vector<missions::Marker>{});
}

inline double skipNightOrFlip(Play& play, bool playing, double clock) {
    if (playing && play.flipCar()) return clock;
    return dayclock::isNight(clock) ? dayclock::morning(clock) : clock;
}
