#pragma once

#include "gen/car.hpp"

namespace gen::formula {

// The parked mesh and the four live wheel joints share these tyre centres.
inline constexpr float axle=1.68f, track=.818f, radius=.348f, tyre=.168f;
inline constexpr glm::vec3 half{1.f,.552f,2.64f}, eye{0,.903f,-.392f};
inline constexpr CarCabin cockpit{{0,.17f,-.215f},{.4f,0,.37f},-.61f,.875f,.118f};

glm::vec3 paint(Model model);
CarSpec spec(Model model);
std::array<std::vector<glm::vec3>,3> hull(float bottom);
CarParts parts(Model model,bool parked,bool close);
std::vector<Vertex> wheel();
glm::mat4 steering(float steer);

// Local coordinates on the steering wheel, shared with the moving speed bar.
std::vector<Vertex> bar();
glm::mat4 barFrame(float kph);

}
