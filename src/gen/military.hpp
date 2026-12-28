#pragma once

#include "military_draw.hpp"
#include "scene.hpp"

#include <array>
#include <vector>

namespace gen {

enum class MilitaryPart { Body, Mount, Gun, Flash, Rotor, Count };
using MilitaryMeshes = std::array<std::vector<Vertex>, std::size_t(MilitaryPart::Count)>;

struct MilitaryPose {
    struct Joint {
        MilitaryPart part;
        glm::mat4 transform;
    };
    // Four spinning rotors can share a single mesh.
    std::array<Joint, 5> joints;
    int count = 0;
};

MilitaryMeshes militaryMeshes(MilitaryKind kind, int side, bool detailed);
MilitaryPose militaryPose(const MilitaryDraw& draw);

}
