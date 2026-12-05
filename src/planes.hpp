// The airfields' aircraft in play (pure, Jolt; town/airfields.hpp). Each airfield has its
// plane: the airstrip's in its hangar (a Cessna or a business jet, by the seed), the air force
// base's fighter on the apron, both facing the runway; and the news helicopter on the news
// station's roof (town/news.hpp). A plane is there while the player is within kNear of where it
// stands (once the colliders under it are in), and goes once they are kFar from it (or was
// left); then its place gets it back. E by the station's front door or its roof hut takes the
// player to the other (lift). E within kReach of the door gets in (the player hidden, as in
// a car); E on the ground gets out by the door. A crash throws the pilot out (Play) and leaves
// a burning wreck. The chase camera sits behind and above, easing round after the nose; the
// mouse swings it, and it eases back.
#pragma once

#include "aircraft.hpp"
#include "camera.hpp"
#include "fx/particles.hpp"
#include "plan.hpp"
#include "vehicle_draw.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <vector>

class Planes {
public:
    static constexpr float kNear = 1500.0f, kFar = 4000.0f, kReach = 6.0f, kLift = 2.5f;
    Planes(phys::World& world, const town::Plan& plan);

    // Spawns and drops planes round the player; ready: the colliders at a place are in.
    void update(glm::dvec3 focus, const std::function<bool(glm::dvec2)>& ready);
    // By the news station's door or roof hut (within kLift): the feet at the other.
    std::optional<glm::vec3> lift(glm::vec3 feet) const;
    bool enter(glm::dvec3 feet);    // into the plane whose door is within kReach
    std::optional<glm::dvec3> leave();  // the feet beside the aircraft at its current altitude
    void abandon() { flown_ = -1, input_ = {}; }  // the player put elsewhere (a respawn)
    bool flying() const { return flown_ >= 0; }
    const phys::Aircraft* flown() const { return flown_ >= 0 ? planes_[std::size_t(flown_)].craft.get() : nullptr; }
    void setInput(const phys::FlightInput& in) { input_ = in; }
    void toggleGear();
    void fly(float dt);  // before the steps of a frame
    void afterStep();
    struct WheelHit {
        phys::Aircraft* aircraft;
        int wheel;
        float distance;
    };
    std::optional<WheelHit> wheelOnRay(glm::vec3 from, glm::vec3 dir, float distance) const;
    // Where the flown plane crashed and its velocity, once (it is no longer flown).
    std::optional<std::pair<glm::dvec3, glm::vec3>> takeCrash();
    void fires(std::vector<fx::Source>& out) const;  // the wrecks burn
    void draws(float alpha, std::vector<AircraftDraw>& out) const;
    void camera(float alpha, glm::vec2 look, float dt, Camera& camera);
    std::size_t count() const { return planes_.size(); }

private:
    struct Slot {
        glm::dvec3 pos{0.0};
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
    std::optional<town::Station> station_;
    std::vector<Plane> planes_;
    int flown_ = -1;
    phys::FlightInput input_;
    float camYaw_ = 0.0f, camPitch_ = 0.0f, lookYaw_ = 0.0f, lookPitch_ = 0.0f;
    bool camSnap_ = true;
};
