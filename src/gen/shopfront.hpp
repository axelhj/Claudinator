// Shop fronts (pure): over a building's glazed ground floor on its street wall, a painted fascia
// with a shop sign (Material::Sign kind 4: a board in its colour with the shop's name,
// shaders/sign.glsl) and a striped canvas awning over each bay's glass. A long front is split
// into shops of two or three bays, each its own name and colours.
#pragma once

#include "gen/facade.hpp"
#include "mesh.hpp"

#include <cstdint>

namespace gen {

inline constexpr int kShopNames = 16;  // kShopNames in shaders/sign.glsl
void shopfront(MeshBuilder& m, const Wall& w, const FacadeSpec& f, std::uint64_t seed, int lod);

}  // namespace gen
