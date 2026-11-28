// A car drawn as a skinned mesh (Renderer::setVehicles): its body and four wheels move on
// their own (driving, knocked about), which instancing (yaw only) cannot show.
#pragma once

#include "gen/plants.hpp"

#include <glm/glm.hpp>

#include <array>

struct VehicleDraw {
    gen::Model model = gen::Model::Sedan;
    glm::vec3 paint{1.0f};
    bool burnt = false;  // a blown-up shell: charred all over
    glm::dvec3 origin{0.0};  // world
    // Relative to origin: the body (model space: front +z, standing on y = 0), then the
    // wheels front-left, front-right, rear-left, rear-right (gen::carWheel space).
    std::array<glm::mat4, 5> joints{};
};
