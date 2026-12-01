// Car models (pure, no GL): sedan, hatchback, pickup, van and taxi (a sedan with a roof
// sign), instanced like plants (gen/plants.hpp: Model::Sedan..Taxi) so they stream, cull and
// switch LOD with the cells.
// Built at the origin standing on y = 0, front toward +z. The body is Material::CarPaint,
// which the instance tint colours; glass, rubber (tyres, bumpers) and aluminium (wheels,
// headlights) ignore the tint (pbr.vert). LOD 0 has round wheels, inset glass, lights and
// bumpers, and a cabin seen through see-through glass (Material::CarGlass: seats, dashboard,
// steering wheel, door cards, headliner); LOD 1 is the body, a dark glass cabin and a box per
// axle.
#pragma once

#include "gen/plants.hpp"

#include <glm/glm.hpp>

#include <vector>

namespace gen {

inline bool isCar(Model m) { return m >= Model::Sedan && m <= Model::Taxi; }
inline constexpr glm::vec3 kTaxiPaint{0.9f, 0.55f, 0.02f};  // linear
std::vector<Vertex> carMesh(Model m, int lod);
// Half the car's bounding box (x width, y height, z length); the box stands on y = 0.
glm::vec3 carHalfExtents(Model m);

// What driving needs (phys::Vehicle): wheels at (±track, wheelR, ±wheelbase / 2).
struct CarSpec {
    float length, width, wheelR, wheelbase, track, wheelHalfWidth, mass;
    glm::vec3 half;  // carHalfExtents
};
CarSpec carSpec(Model m);
// A driven car in parts: LOD 0 without its wheels, front doors and steering wheel (with its
// interior and see-through glass, or dark glass and none); the doors as they are shut (turn
// them with carDoorFrame); the steering wheel round its centre (carSteeringFrame; none
// without the interior); and one wheel centred on the origin (axle along x, hub toward +x;
// turn it half round for the left side).
struct CarParts {
    std::vector<Vertex> body, doors[2], steering;  // doors: +x (the driver's), -x
};
CarParts carParts(Model m, bool interior);
// The driver's eyes in the model (first person); the driver sits at +x.
glm::vec3 carEye(Model m);
// Getting in (boarding.hpp), in the model: the driver's seat (its cushion's top, where a
// sitting person's origin goes), the driver's door hinge (+x, at its front edge) and the
// door's back edge (z).
struct CarCabin {
    glm::vec3 seat, hinge;
    float doorBack, headroom;  // height above the seat under the headliner
};
CarCabin carCabin(Model m);
inline constexpr float kDoorOpen = 1.1f;   // rad: a door fully open
inline constexpr float kSteeringRim = 0.19f;
inline constexpr float kWheelLock = 2.4f;  // rad the steering wheel turns at full lock
// The steering wheel's frame (model space) turned by `steer` (-1 left .. 1 right).
glm::mat4 carSteeringFrame(Model m, float steer);
// A front door's frame (side 0 = +x, 1 = -x) swung `open` (0 shut .. 1 open) about its hinge.
glm::mat4 carDoorFrame(Model m, int side, float open);
std::vector<Vertex> carWheel(Model m);

}  // namespace gen
