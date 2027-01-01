                                                                                             
#pragma once

#include "gen/boat.hpp"
#include "vehicle.hpp"
#include "vehicle_draw.hpp"
#include "sea.hpp"

#include <glm/gtc/quaternion.hpp>

namespace terrain { class Island; }

namespace phys {

class Boat {
public:
    Boat(World& world, gen::BoatKind kind, glm::dvec3 at, float yaw, glm::vec3 velocity = {});
    ~Boat();
    Boat(const Boat&) = delete;
    Boat& operator=(const Boat&) = delete;

    void step(const DriveInput& input, sea::Waves waves, const terrain::Island* land = nullptr);
    void afterStep();
    glm::vec3 position() const { return glm::vec3(current_.pos); }
    glm::dvec3 precisePosition(float alpha = 1.0f) const { return glm::mix(previous_.pos, current_.pos, double(alpha)); }
    void moor(glm::dvec2 at, glm::dvec2 heading);
    glm::vec3 velocity() const;
    glm::vec3 forward() const { return current_.rot * glm::vec3(0, 0, 1); }
    glm::mat4 body(float alpha) const;
    void teleport(glm::dvec3 at);
    void resume(const Boat& old);
    float heading() const;
    float motorThrottle() const { return motorThrottle_; }
    float sailAngle() const { return sailAngle_; }
    gen::BoatKind kind() const { return kind_; }
    JPH::BodyID id() const { return body_; }

private:
    struct Pose { glm::dvec3 pos; glm::quat rot; };
    Pose read() const;

    World& world_;
    gen::BoatKind kind_;
    JPH::BodyID body_;
    Pose previous_, current_;
    float sailAngle_ = 0.0f, motorThrottle_ = 0.0f;
};

}                   
