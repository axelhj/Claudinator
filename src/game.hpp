// What one seed makes (app only): the world streamed round the camera, its people, the game
// (play.hpp) and its missions (missions/director.hpp; progress in missions.txt next to the exe).
#pragma once

#include "missions/director.hpp"
#include "missions/givers.hpp"
#include "camera.hpp"
#include "people.hpp"
#include "play.hpp"
#include "renderer.hpp"
#include "world.hpp"

#include <SDL3/SDL.h>

#include <cstdint>
#include <filesystem>
#include <vector>

struct Game {
    std::uint32_t seed;
    World world;
    People people;
    Play play;
    missions::Director missions;
    missions::Givers givers{people};
    Game(std::uint32_t s, int threads)
        : seed(s), world(s, threads), people(s), play(world.plan(), &people), missions(world.plan(), progressFile()) {}

    static std::filesystem::path progressFile() {
        const char* base = SDL_GetBasePath();
        return std::filesystem::path(base ? base : "") / "missions.txt";
    }
    glm::dvec2 at() const { return {play.focus().x, play.focus().z}; }  // the player, or their car
    // After play.update: what happened to the player this frame; a talking giver takes the
    // camera (a narrow lens, half-body).
    void updateMissions(float dt, Camera& camera) {
        missions::Status s;
        s.at = at();
        missions.update(s, dt);
        const float speed = dt > 0.0f ? float(glm::length(s.at - last_) / double(dt)) : 0.0f;
        last_ = s.at;
        givers.update(missions, world.plan(), s.at, speed, play.driving(), dt);
        glm::dvec3 eye, target;
        camera.fovY = glm::radians(givers.shot(eye, target) ? 32.0f : 60.0f);
        if (givers.talking() >= 0) camera.pos = glm::vec3(eye), camera.lookAt(glm::vec3(target));
    }
    // E while a giver talks: takes the job. False if nobody talks.
    bool accept() {
        const int id = givers.talking();
        givers.stopTalk();
        return id >= 0 && missions.start(id);
    }

private:
    glm::dvec2 last_{0.0};
};

// Hands the renderer this frame's driven and knocked cars, fence panels and mission markers
// (nothing of play while flying).
inline void feedRenderer(Renderer& r, const Game& g, bool playing) {
    std::vector<VehicleDraw> cars;
    if (playing) g.play.vehicles(cars);
    r.setVehicles(cars);
    r.setHiddenCars(playing ? g.play.hiddenCars() : std::vector<glm::dvec3>{});
    std::vector<phys::FenceDraw> panels;
    std::vector<phys::FenceHole> holes;
    if (playing) g.play.fences(panels, holes);
    r.setFences(panels, holes);
    r.setMarkers(playing ? g.missions.markers(g.at()) : std::vector<missions::Marker>{});
}
