// Knocked fence panels to draw (phys::Fences -> Renderer::setFences), like vehicle_draw.hpp.
#pragma once

#include <glm/glm.hpp>

#include <cstdint>

namespace phys {

// A knocked panel to draw: its mesh (fencePanelMesh of length, height, windowId, colour) at
// `origin` turned by `rot` (the body's frame; the mesh is centred on it).
struct FenceDraw {
    float length = 2.4f, height = 1.0f;
    std::uint32_t windowId = 0;
    glm::vec3 color{1.0f};
    glm::dvec3 origin{0.0};
    glm::mat4 rot{1.0f};
};
// Where a knocked panel stood: its bottom edge a -> b (world) and height.
struct FenceHole {
    glm::dvec3 a{0.0}, b{0.0};
    float height = 1.0f;
};

}  // namespace phys
