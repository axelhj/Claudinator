#include "physics.hpp"

#include <Jolt/Core/Factory.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/ShapeCast.h>
#include <Jolt/Physics/PhysicsSettings.h>
#include <Jolt/RegisterTypes.h>

#include <cmath>
#include <mutex>

namespace phys {

namespace {

// Jolt's allocator, factory and type registry are process-wide: set up once, never torn down.
void registerJolt() {
    static std::once_flag once;
    std::call_once(once, [] {
        JPH::RegisterDefaultAllocator();
        JPH::Factory::sInstance = new JPH::Factory();
        JPH::RegisterTypes();
    });
}

class BroadPhaseLayers final : public JPH::BroadPhaseLayerInterface {
public:
    JPH::uint GetNumBroadPhaseLayers() const override { return layers::kCount; }
    JPH::BroadPhaseLayer GetBroadPhaseLayer(JPH::ObjectLayer layer) const override {
        return JPH::BroadPhaseLayer(JPH::BroadPhaseLayer::Type(layer));
    }
#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
    const char* GetBroadPhaseLayerName(JPH::BroadPhaseLayer layer) const override {
        return layer.GetValue() == layers::kStatic ? "static" : "moving";
    }
#endif
};

// Static never meets static; everything else collides.
class ObjectVsBroadPhase final : public JPH::ObjectVsBroadPhaseLayerFilter {
public:
    bool ShouldCollide(JPH::ObjectLayer a, JPH::BroadPhaseLayer b) const override {
        return a != layers::kStatic || b.GetValue() != layers::kStatic;
    }
};
class ObjectPairs final : public JPH::ObjectLayerPairFilter {
public:
    bool ShouldCollide(JPH::ObjectLayer a, JPH::ObjectLayer b) const override {
        return a != layers::kStatic || b != layers::kStatic;
    }
};

}  // namespace

struct World::Layers {
    BroadPhaseLayers broadPhase;
    ObjectVsBroadPhase objectVsBroadPhase;
    ObjectPairs pairs;
};

World::World() {
    registerJolt();
    layers_ = std::make_unique<Layers>();
    temp_ = std::make_unique<JPH::TempAllocatorImpl>(16u << 20);
    jobs_ = std::make_unique<JPH::JobSystemThreadPool>(JPH::cMaxPhysicsJobs,
                                                       JPH::cMaxPhysicsBarriers, 2);
    system_ = std::make_unique<JPH::PhysicsSystem>();
    system_->Init(16384, 0, 16384, 8192, layers_->broadPhase, layers_->objectVsBroadPhase,
                  layers_->pairs);
}

World::~World() = default;

int World::due(float dt) {
    clock_ += dt;
    int n = 0;
    while (clock_ >= kStep && n < kMaxSteps) clock_ -= kStep, ++n;
    if (n == kMaxSteps) clock_ = std::fmod(clock_, kStep);
    return n;
}

void World::step() { system_->Update(kStep, 1, temp_.get(), jobs_.get()); }

std::vector<JPH::BodyID> World::addStatic(const gen::CellColliders& c) {
    std::vector<JPH::BodyID> ids;
    JPH::BodyInterface& bi = bodies();
    const glm::dvec2 o = grid::cellOrigin(c.cell);
    const JPH::RVec3 origin(float(o.x), 0.0f, float(o.y));
    if (c.triangles.size() >= 3) {
        JPH::TriangleList tris;
        tris.reserve(c.triangles.size() / 3);
        for (std::size_t i = 0; i + 2 < c.triangles.size(); i += 3) {
            const glm::vec3 &a = c.triangles[i], &b = c.triangles[i + 1], &d = c.triangles[i + 2];
            tris.push_back(JPH::Triangle(JPH::Float3(a.x, a.y, a.z), JPH::Float3(b.x, b.y, b.z),
                                         JPH::Float3(d.x, d.y, d.z)));
        }
        JPH::MeshShapeSettings mesh(tris);
        const JPH::ShapeSettings::ShapeResult r = mesh.Create();
        if (r.IsValid()) {
            JPH::BodyCreationSettings s(r.Get(), origin, JPH::Quat::sIdentity(),
                                        JPH::EMotionType::Static, layers::kStatic);
            s.mFriction = World::kGroundFriction;
            ids.push_back(bi.CreateAndAddBody(s, JPH::EActivation::DontActivate));
        }
    }
    for (const gen::ColliderBox& b : c.boxes) {
        const JPH::Quat turn = JPH::Quat::sRotation(JPH::Vec3::sAxisY(),
                                                    std::atan2(b.forward.x, b.forward.y));
        JPH::BodyCreationSettings s(new JPH::BoxShape(toJolt(b.half)), origin + toJolt(b.centre),
                                    turn, JPH::EMotionType::Static, layers::kStatic);
        s.mFriction = World::kGroundFriction;
        ids.push_back(bi.CreateAndAddBody(s, JPH::EActivation::DontActivate));
    }
    return ids;
}

void World::remove(const std::vector<JPH::BodyID>& ids) {
    JPH::BodyInterface& bi = bodies();
    for (const JPH::BodyID id : ids) {
        bi.RemoveBody(id);
        bi.DestroyBody(id);
    }
}

float World::sphereCast(glm::vec3 from, glm::vec3 dir, float maxDist, float radius) const {
    JPH::SphereShape sphere(radius);
    sphere.SetEmbedded();
    const JPH::RShapeCast cast(&sphere, JPH::Vec3::sReplicate(1.0f),
                               JPH::RMat44::sTranslation(toJolt(from)), toJolt(dir * maxDist));
    JPH::ShapeCastSettings settings;
    JPH::ClosestHitCollisionCollector<JPH::CastShapeCollector> hit;
    system_->GetNarrowPhaseQuery().CastShape(
        cast, settings, JPH::RVec3::sZero(), hit,
        JPH::SpecifiedBroadPhaseLayerFilter(JPH::BroadPhaseLayer(layers::kStatic)),
        JPH::SpecifiedObjectLayerFilter(layers::kStatic));
    return hit.HadHit() ? hit.mHit.mFraction * maxDist : maxDist;
}

float World::groundBelow(float x, float z, float yTop, float yBottom) const {
    const JPH::RRayCast ray(JPH::RVec3(x, yTop, z), JPH::Vec3(0.0f, yBottom - yTop, 0.0f));
    JPH::RayCastResult hit;
    if (!system_->GetNarrowPhaseQuery().CastRay(
            ray, hit, JPH::SpecifiedBroadPhaseLayerFilter(JPH::BroadPhaseLayer(layers::kStatic)),
            JPH::SpecifiedObjectLayerFilter(layers::kStatic)))
        return yBottom;
    return yTop + (yBottom - yTop) * hit.mFraction;
}

}  // namespace phys
