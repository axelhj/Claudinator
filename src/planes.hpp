// The airfields' aircraft in play (pure, Jolt; town/airfields.hpp). Each airfield has its
// plane: the airstrip's in its hangar (a Cessna or a business jet, by the seed), the air force
// base's fighter on the apron, both facing the runway. A plane is there while the player is
// within kNear of where it stands (or was left), and goes once they are kFar from it; then the
// airfield gets its plane back. E within kReach of the door gets in (the player hidden, as in
// a car); E on the ground gets out by the door. A crash throws the pilot out (Play) and leaves
// a burning wreck. The chase camera sits behind and above, easing round after the nose; the
// mouse swings it, and it eases back.
#pragma once

#include "aircraft.hpp"
#include "camera.hpp"
#include "fx/particles.hpp"
#include "plan.hpp"
#include "vehicle_draw.hpp"

#include <memory>
#include <optional>
#include <vector>

class Planes {
public:
    static constexpr float kNear = 1500.0f, kFar = 4000.0f, kReach = 6.0f;
    Planes(phys::World& world, const town::Plan& plan);

    void update(glm::vec3 focus);  // spawns and drops planes round the player
    bool enter(glm::vec3 feet);    // into the plane whose door is within kReach
    std::optional<glm::vec3> leave();  // the feet by the door; none while off the ground
    void abandon() { flown_ = -1, input_ = {}; }  // the player put elsewhere (a respawn)
    bool flying() const { return flown_ >= 0; }
    const phys::Aircraft* flown() const { return flown_ >= 0 ? planes_[std::size_t(flown_)].craft.get() : nullptr; }
    void setInput(const phys::FlightInput& in) { input_ = in; }
    void toggleGear();
    void fly(float dt);  // before the steps of a frame
    void afterStep();
    // Where the flown plane crashed and its velocity, once (it is no longer flown).
    std::optional<std::pair<glm::vec3, glm::vec3>> takeCrash();
    void fires(std::vector<fx::Source>& out) const;  // the wrecks burn
    void draws(float alpha, std::vector<AircraftDraw>& out) const;
    void camera(float alpha, glm::vec2 look, float dt, Camera& camera);
    std::size_t count() const { return planes_.size(); }

private:
    struct Slot {
        glm::vec3 pos{0.0f};
        float yaw = 0.0f;
        gen::Craft craft = gen::Craft::Cessna;
    };
    struct Plane {
        std::unique_ptr<phys::Aircraft> craft;
        int slot = -1;
        bool reported = false;  // its crash
    };
    phys::World& world_;
    const town::Plan& plan_;
    std::vector<Slot> slots_;
    std::vector<Plane> planes_;
    int flown_ = -1;
    phys::FlightInput input_;
    float camYaw_ = 0.0f, camPitch_ = 0.0f, lookYaw_ = 0.0f, lookPitch_ = 0.0f;
    bool camSnap_ = true;
};
