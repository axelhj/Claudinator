                                                                              
#pragma once

#include "boat_physics.hpp"
#include "harbour.hpp"
#include "shipping.hpp"

#include <optional>

namespace sea {

glm::dvec2 slip(const town::Harbour& marina, gen::BoatKind kind);

class Boats {
public:
    Boats(phys::World& world, const town::Plan& plan);

    bool enter(glm::dvec3 feet, sea::Waves waves);
    bool hijack(sea::Waves waves);
    std::optional<glm::dvec3> leave();
    std::size_t drivenSlot() const;
    std::uint64_t seedAt(std::size_t i) const { return slots_[i].seed; }
    void respawn(std::size_t index,gen::BoatKind kind,std::uint64_t seed,glm::dvec3 at,float yaw);
    void crossOcean(const Boats& old, glm::dvec3 shift);
    void abandon() { driven_ = nullptr; }
    phys::Boat* driven() { return driven_; }
    const phys::Boat* driven() const { return driven_; }
    void stream(glm::dvec2 focus, sea::Waves waves);
    void step(const phys::DriveInput& in, sea::Waves waves);
    void afterStep(float seconds);
    void draws(glm::dvec3 eye, float alpha, sea::Waves waves, std::vector<BoatDraw>& out, bool cockpit = false) const;
    const auto& wake() const { return wake_; }

private:
    struct Slot {
        gen::BoatKind kind;
        std::uint64_t seed;
        glm::dvec2 at, heading;
        std::unique_ptr<phys::Boat> body;
        std::optional<BoatDraw> grounded{};
        bool moored = false;
    };

    phys::World& world_;
    const town::Plan& plan_;
    Shipping shipping_;
    std::vector<BoatRoute> river_;
    std::vector<Slot> slots_;
    phys::Boat* driven_ = nullptr;
    std::vector<BoatWake> wake_;
};

}                  
