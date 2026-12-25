#include "vehicle.hpp"

namespace phys {

std::optional<float> Vehicle::frontRollingAngle(float speed) const {
    const auto& bodies = world_.bodies();
    const auto center = bodies.GetCenterOfMassPosition(body_);
    const glm::vec3 linear = velocity();
    const glm::vec3 angular = toGlm(bodies.GetAngularVelocity(body_));
    const glm::vec3 forward = cur_.rot * glm::vec3(0, 0, 1);
    const glm::vec3 up = cur_.rot * glm::vec3(0, 1, 0);
    float angle = 0.0f;
    int contacts = 0;

    // Contact data and chassis velocity come from the same completed physics step.
    for (JPH::uint index = 0; index < 2; ++index) {
        const auto* wheel = constraint_->GetWheel(index);
        if (!wheel->HasContact()) continue;

        const auto normal = toGlm(wheel->GetContactNormal());
        const auto tangent = forward - glm::dot(forward, normal) * normal;
        if (glm::dot(normal, up) < .5f) continue;
        const auto ahead = glm::normalize(tangent);
        const auto left = glm::cross(ahead, normal);
        const auto offset = toGlm(wheel->GetContactPosition() - center);
        const auto contactVelocity = (linear + glm::cross(angular, offset)) * (speed < 0.0f ? -1.0f : 1.0f);
        const float longitudinal = glm::dot(contactVelocity, ahead);
        if (longitudinal < 1.0f) continue;

        angle += std::atan2(glm::dot(contactVelocity, left), longitudinal);
        ++contacts;
    }

    return contacts > 0 ? std::optional<float>(angle / float(contacts)) : std::nullopt;
}

} // namespace phys
