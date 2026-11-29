// The aircraft models (pure): a Cessna-size high-wing single, a business jet (low swept wing,
// two engines at the tail, a T-tail), a fighter (delta wing, one fin, a bubble canopy) and the
// news helicopter (a rounded cabin, a tail boom, skids, a two-blade rotor spun about y).
// Model space as the cars': +z forward, +y up, +x the left wing; standing on its wheels on
// y = 0. Three meshes each, drawn as joints (Renderer::setAircraft): the body, the propeller
// (spun about the hub, none on jets) and the landing gear (scaled away when retracted).
// The spec carries what the flight model needs (phys::Aircraft).
#pragma once

#include "scene.hpp"

#include <glm/glm.hpp>

#include <cstdint>
#include <vector>

namespace gen {

enum class Craft : std::uint8_t { Cessna, Jet, Fighter, Heli, Count };

struct CraftSpec {
    float mass = 1100.0f;                 // kg
    float vMax = 97.0f, vTakeoff = 69.0f;  // m/s: level top speed; flies off at about this
    float accel = 7.0f;                    // m/s² of full thrust, standing
    float rollRate = 2.2f, pitchRate = 0.9f, yawRate = 0.5f;  // rad/s at full controls
    glm::vec3 nose{0.0f}, mainL{0.0f};    // wheels' ground contacts at rest (mainR mirrors mainL)
    float strut = 0.6f, wheelR = 0.3f;    // suspension travel, wheel radius
    glm::vec3 hullCentre{0.0f}, hullHalf{0.5f};  // collision boxes: the fuselage, the wing
    glm::vec3 wingCentre{0.0f}, wingHalf{0.5f};
    glm::vec3 prop{0.0f};                 // the propeller (rotor) hub (none if y = 0)
    glm::vec3 door{0.0f};                 // the player gets in and out here (beside it, on the ground)
    glm::vec3 eye{0.0f};                  // the pilot's eye (first person, car_camera.hpp)
    std::vector<glm::vec3> probes;        // nose, tail, wing tips, belly: what hits the ground
};
CraftSpec craftSpec(Craft c);

std::vector<Vertex> craftBody(Craft c);
std::vector<Vertex> craftProp(Craft c);  // empty if none
std::vector<Vertex> craftGear(Craft c);

}  // namespace gen
