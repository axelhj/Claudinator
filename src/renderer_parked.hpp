#pragma once

#include "gen/car.hpp"
#include "vulkan_draw.hpp"

// Parked models are instanced in the cell until a vehicle is taken or
// displaced. Use the same cell-relative test for the colour and shadow pass.
inline void parkedSlots(vk::DrawUniforms& draw, const gen::InstanceGroup& group, glm::dvec3 cell,
                        glm::dvec3 origin, const std::vector<glm::dvec3>& hidden) {
    draw.uHiddenSlotCount = 0;
    draw.uParkedCar = gen::isCar(group.model);
    if (!draw.uParkedCar) return;
    for (const auto& pos : hidden) {
        const auto slot = glm::vec3(pos-cell);
        if (glm::any(glm::lessThan(slot,group.lo-glm::vec3(.4f))) ||
            glm::any(glm::greaterThan(slot,group.hi+glm::vec3(.4f)))) continue;
        draw.uHiddenSlots[draw.uHiddenSlotCount++].value = {glm::vec3(pos-origin),0.f};
        if (std::size_t(draw.uHiddenSlotCount)==draw.uHiddenSlots.size()) break;
    }
}
