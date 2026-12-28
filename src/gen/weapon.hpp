#pragma once

#include "scene.hpp"
#include "weapons.hpp"

#include <vector>

namespace gen {

struct WeaponParts {
    std::vector<Vertex> body;
    std::vector<Vertex> barrels;
};

WeaponParts weaponParts(weapons::Id id, weapons::Visual visual = weapons::Visual::Item);
glm::mat4 barrelPose(const weapons::Draw& item);
std::vector<Vertex> weaponTable();

}
