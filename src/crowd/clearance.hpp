#pragma once

#include "physics.hpp"

#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/ShapeCast.h>

namespace crowd {

// Only the feet can clear a kerb. Sweep the rest of the standing body
// against the world, including thin rails and sleeping fence panels.
// Moving cars are handled separately by the walker's traffic response.
class Clearance {
public:
    static constexpr float kStep = .26f;
    Clearance(phys::World& world, float radius, float height, float feet, bool grounded)
        : world_(world), body_((height - kStep) * .5f - radius, radius),
          centre_(feet + (height + kStep) * .5f), feet_(feet), grounded_(grounded) {
        body_.SetEmbedded();
    }

    bool obstructed(glm::dvec2 from, glm::dvec2 to) {
        const auto delta = to - from;
        const JPH::RVec3 start(from.x,centre_,from.y);
        const JPH::RShapeCast path(&body_, JPH::Vec3::sReplicate(1.f),
            JPH::RMat44::sTranslation(start),
            JPH::Vec3(float(delta.x), from == to ? .001f : 0.f, float(delta.y)));
        JPH::AnyHitCollisionCollector<JPH::CastShapeCollector> hit;
        struct Obstacles final : JPH::BodyFilter {
            bool ShouldCollideLocked(const JPH::Body& body) const override {
                return body.IsStatic() || (body.GetObjectLayer()==phys::layers::kMoving &&
                       (body.GetUserData()&phys::tag::kKind)!=phys::tag::kCar);
            }
        };
        world_.system().GetNarrowPhaseQuery().CastShape(path, JPH::ShapeCastSettings{}, start,
                                                        hit, {}, {}, Obstacles{});
        if (hit.HadHit()) return true;
        const auto y = floor(to);
        return y > feet_ + kStep || (grounded_ && y < feet_ - .45f);
    }

    // Reuse the accepted step's support ray. Probing a possible detour
    // must not change the walker's actual elevation.
    void settle(glm::dvec2 at, float& y, bool& grounded) {
        const auto height = floor(at);
        if (height <= feet_ + kStep && height >= feet_ - .45f) {
            grounded = true;
            y = height;
        }
    }

private:
    float floor(glm::dvec2 at) {
        if (at != sampled_) {
            sampled_ = at;
            const float bottom=feet_-.65f;
            const auto ray=[&](glm::dvec2 p){ return world_.groundBelow(p.x,p.y,feet_+.38f,bottom); };
            ground_=ray(at);
            // A vertical ray can land exactly on a quantized terrain edge.
            // Recover only on a miss between two matching supports less
            // than a centimetre apart. A real drop still blocks the step.
            if (grounded_ && ground_==bottom) {
                constexpr glm::dvec2 d(.003,.0015);
                const float a=ray(at+d),b=ray(at-d);
                if (a>bottom && b>bottom && std::abs(a-b)<.01f) ground_=(a+b)*.5f;
            }
        }
        return ground_;
    }
    phys::World& world_;
    JPH::CapsuleShape body_;
    float centre_, feet_;
    bool grounded_;
    glm::dvec2 sampled_{1e9f};
    float ground_ = 0.f;
};

}
