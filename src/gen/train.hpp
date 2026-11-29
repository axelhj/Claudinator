// The high-speed train's cars (pure): white, a dark window band, a red stripe, two doors each
// side near the ends, a skirt and two bogies; the end cars with a long nose, a windscreen and
// headlamps. Model space as the cars': origin on the rail top under the car's middle, +z
// forward, +y up, +x left. A train is kTrainCars of them (trains.hpp); the tail car is the
// head car turned round.
#pragma once

#include "scene.hpp"

#include <glm/glm.hpp>

#include <vector>

namespace gen {

inline constexpr int kTrainCars = 8;
inline constexpr float kCarLength = 25.0f;  // m over the body
inline constexpr float kCarGap = 0.6f;      // m between bodies
inline constexpr float kBogie = 8.8f;       // m from the middle to each bogie's centre
inline constexpr float kDoorZ = 10.8f;      // m from the middle to each door (both sides)
inline constexpr float kCarHalfWidth = 1.45f, kCarFloor = 1.25f;

std::vector<Vertex> trainHead();
std::vector<Vertex> trainCar(bool pantograph);

}  // namespace gen
