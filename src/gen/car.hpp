// Car models (pure, no GL): sedan, hatchback, pickup and van, instanced like plants
// (gen/plants.hpp: Model::Sedan..Van) so they stream, cull and switch LOD with the cells.
// Built at the origin standing on y = 0, front toward +z. The body is Material::CarPaint,
// which the instance tint colours; glass, rubber (tyres, bumpers) and aluminium (wheels,
// headlights) ignore the tint (pbr.vert). LOD 0 has round wheels, inset glass, lights and
// bumpers; LOD 1 is the body, a glass cabin and a box per axle.
#pragma once

#include "gen/plants.hpp"

#include <glm/glm.hpp>

#include <vector>

namespace gen {

inline bool isCar(Model m) { return m >= Model::Sedan && m <= Model::Van; }
std::vector<Vertex> carMesh(Model m, int lod);
// Half the car's bounding box (x width, y height, z length); the box stands on y = 0.
glm::vec3 carHalfExtents(Model m);

}  // namespace gen
