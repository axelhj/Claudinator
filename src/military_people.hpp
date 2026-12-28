#pragma once

#include "people.hpp"
#include "battle_host.hpp"

namespace military {

enum class Role { Infantry, Ops, Drone, Pilot, Crew };

// Side 1 wears black. Side 2 wears woodland camouflage.
int variant(int side, Role role);

// Yaw turns from +Z towards +X. Phase advances by 2 pi per stride or idle cycle.
void append(const People& people, glm::dvec3 feet, float yaw, int side, Role role, float phase, bool walking,
            std::vector<int>& variants, std::vector<glm::dvec3>& positions, std::vector<glm::mat4>& joints,
            battle::Posture posture=battle::Posture::Standing,glm::vec3 up={0,1,0},
            std::optional<float> aim={});

}
