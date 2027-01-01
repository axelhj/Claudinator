#pragma once

#include "gen/wheel_loader.hpp"
#include "physics.hpp"

#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>
#include <Jolt/Physics/Collision/Shape/OffsetCenterOfMassShape.h>

#include <map>
#include <mutex>
#include <tuple>

namespace phys::collision {

using Shape=JPH::RefConst<JPH::Shape>;
inline constexpr float loaderCom=1.18f;

// A single fixed centre preserves suspension, chassis inertia and wheel
// positions when the moving bucket hull is replaced.
inline Shape centred(const Shape& shape,float height,float z=0.f) {
    return JPH::OffsetCenterOfMassShapeSettings(
        JPH::Vec3(0.f,height,z)-shape->GetCenterOfMass(),shape).Create().Get();
}

// Only loaders use steps. Quantising to .005 rad keeps pin position
// error below 7 mm and bounds the reusable shape cache at 255 poses.
inline Shape chassis(const gen::CarSpec& spec,float bottom,int step=0) {
    static std::mutex mutex;
    static std::map<std::tuple<gen::Model,float,int>,Shape> cache;
    const auto key = std::tuple(spec.model,bottom,step);
    const std::lock_guard lock(mutex);
    if (const auto it = cache.find(key); it != cache.end()) return it->second;
    JPH::StaticCompoundShapeSettings parts;
    const auto geometry=step ? gen::loader::hull(bottom,step*.005f) : gen::carCollisionHull(spec.model,bottom);
    for (const auto& vertices : geometry) {
        if (vertices.empty()) continue;
        JPH::Array<JPH::Vec3> points;
        for (const auto v : vertices) points.push_back(toJolt(v));
        auto hull = JPH::ConvexHullShapeSettings(std::move(points), 0.025f).Create();
        parts.AddShape(JPH::Vec3::sZero(), JPH::Quat::sIdentity(), hull.Get());
    }
    return cache.emplace(key, parts.Create().Get()).first->second;
}

}
