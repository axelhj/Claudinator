#pragma once

#include "gen/colliders.hpp"
#include "gen/placement.hpp"

#include <optional>
#include <vector>

namespace gen {

enum class InteriorUse { House, Shop, Office, Tower };

struct InteriorFloor {
    Footprint bounds;
    float base, top;
};

struct InteriorPlan {
    InteriorUse use;
    std::uint64_t seed;
    glm::dvec3 origin;
    glm::vec2 front;
    std::vector<InteriorFloor> floors;
    glm::vec3 door;
    glm::vec3 aperture;
    glm::vec3 local(glm::dvec3 world) const;
    glm::dvec3 world(glm::vec3 local) const;
};

std::optional<InteriorPlan> interiorPlan(const Placement& placement, glm::dvec2 cellOrigin);

struct InteriorGeometry {
    std::vector<Vertex> mesh;
    CellColliders collision;
};

InteriorGeometry interiorShell(const InteriorPlan& plan);
inline constexpr std::uint32_t kIndoorSurface = 0x7FFFE130u;

}  // namespace gen
