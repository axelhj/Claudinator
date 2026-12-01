// The marina's boat slips, boarding and the boats put into the physics world.
#pragma once

#include "boat_physics.hpp"
#include "harbour.hpp"

#include <optional>

namespace sea {

glm::dvec2 slip(const town::Harbour& marina, gen::BoatKind kind);

class Boats {
public:
    Boats(phys::World& world, const town::Plan& plan);

    bool enter(glm::vec3 feet, float seconds);
    std::optional<glm::vec3> leave();
    void abandon() { driven_ = nullptr; }
    const phys::Boat* driven() const { return driven_; }
    void parkBeyond(glm::dvec2 focus, float seconds);
    void step(const phys::DriveInput& in, float seconds);
    void afterStep(float seconds);
    void draws(glm::dvec3 eye, float alpha, float seconds, std::vector<BoatDraw>& out) const;
    const auto& wake() const { return wake_; }

private:
    struct Slot {
        gen::BoatKind kind;
        std::uint64_t seed;
        glm::dvec2 at, heading;
        std::unique_ptr<phys::Boat> body;
        std::optional<BoatDraw> grounded{};
    };

    phys::World& world_;
    const town::Plan& plan_;
    std::vector<Slot> slots_;
    phys::Boat* driven_ = nullptr;
    std::vector<BoatWake> wake_;
};

}  // namespace sea
