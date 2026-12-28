#include "fences.hpp"

#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/BodyFilter.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/ShapeCast.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>

#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>

namespace phys {

namespace {

using grid::key;

float length(const gen::FencePanel& p) { return glm::length(glm::vec2(p.b.x - p.a.x, p.b.z - p.a.z)); }

}              

Fences::~Fences() {
    std::vector<JPH::BodyID> ids;
    for (const auto& [k, panels] : cells_)
        for (const Panel& p : panels) ids.push_back(p.body);
    world_.remove(ids);
}

void Fences::add(grid::CellCoord cell, const std::vector<gen::FencePanel>& panels) {
    std::vector<Panel>& out = cells_[key(cell)];
    if (!out.empty()) return;
    const glm::dvec2 o = grid::cellOrigin(cell);
    const glm::vec3 offset(float(o.x), 0.0f, float(o.y));
    JPH::BodyInterface& bi = world_.bodies();
    const auto old = fallen_.find(key(cell));
    std::size_t next = 0;
    for (const gen::FencePanel& f : panels) {
        const float len = length(f);
        if (len < 0.2f) continue;
        Panel p{f, {}, {}, false};
        p.spec.a += offset, p.spec.b += offset;
                                                                                      
        p.rest = (p.spec.a + p.spec.b) * 0.5f + glm::vec3(0.0f, 0.5f * f.height + 0.04f, 0.0f);
        const float yaw = std::atan2(-(p.spec.b.z - p.spec.a.z), p.spec.b.x - p.spec.a.x);
        JPH::BodyCreationSettings s(new JPH::BoxShape(JPH::Vec3(0.5f * len, 0.5f * f.height, 0.04f), 0.02f),
                                    toJoltPos(glm::dvec3(p.rest)), JPH::Quat::sRotation(JPH::Vec3::sAxisY(), yaw),
                                    JPH::EMotionType::Dynamic, layers::kMoving);
        s.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
        s.mMassPropertiesOverride.mMass = kMass;
        s.mFriction = 0.6f;
        auto activation = JPH::EActivation::DontActivate;
        if (old != fallen_.end() && next < old->second.size() && old->second[next].index == out.size()) {
            const auto& pose = old->second[next++];
            if (pose.rest == p.rest) {
                s.mPosition = pose.at;
                s.mRotation = pose.rotation;
                s.mLinearVelocity = pose.linear;
                s.mAngularVelocity = pose.angular;
                if (pose.active) activation = JPH::EActivation::Activate;
                p.knocked = true;
            }
        }
        p.body = bi.CreateAndAddBody(s, activation);
        out.push_back(p);
    }
    if (old != fallen_.end()) fallen_.erase(old);
    for (auto& p : out) byBody_.emplace(p.body.GetIndexAndSequenceNumber(), &p);
}

void Fences::remove(grid::CellCoord cell) {
    const auto it = cells_.find(key(cell));
    if (it == cells_.end()) return;
    std::vector<JPH::BodyID> ids;
    const auto& bi = world_.bodies();
    for (const Panel& p : it->second) {
        // Save only damaged panels. Deterministic cell generation restores
        // their slots and even a fall interrupted by streaming can finish.
        if (p.knocked)
            fallen_[it->first].push_back({ids.size(), p.rest, bi.GetPosition(p.body), bi.GetRotation(p.body),
                                          bi.GetLinearVelocity(p.body), bi.GetAngularVelocity(p.body), bi.IsActive(p.body)});
        byBody_.erase(p.body.GetIndexAndSequenceNumber());
        ids.push_back(p.body);
    }
    world_.remove(ids);
    cells_.erase(it);
}

void Fences::pushThrough(JPH::BodyID mover, glm::vec3 movement, bool vehicle) {
    if (byBody_.empty() || mover.IsInvalid()) return;
    const glm::vec3 flat(movement.x, 0.f, movement.z);
    const float distance = glm::length(flat);
    if (!(distance > 0.f)) return;
    const auto* body = world_.system().GetBodyLockInterfaceNoLock().TryGetBody(mover);
    if (!body) return;

    // Kinematic formation updates leave sleeping panels untouched. Sweep
    // from the previous location in the direction of travel. Casting out
    // of an already overlapping hull would discard front-edge hits.
    struct Filter final : JPH::BodyFilter {
        using Lookup = std::unordered_map<std::uint32_t, Panel*>;
        const Lookup& lookup;
        explicit Filter(const Lookup& bodies) : lookup(bodies) {}
        bool ShouldCollide(const JPH::BodyID& id) const override {
            return lookup.contains(id.GetIndexAndSequenceNumber());
        }
    };
    const auto previous = body->GetCenterOfMassPosition() - toJoltPos(glm::dvec3(movement));
    const auto start = JPH::RMat44::sRotationTranslation(body->GetRotation(), previous);
    const JPH::RShapeCast path(body->GetShape(), JPH::Vec3::sReplicate(1.f), start, toJolt(movement));
    JPH::AllHitCollisionCollector<JPH::CastShapeCollector> hits;
    world_.system().GetNarrowPhaseQuery().CastShape(path, {}, JPH::RVec3::sZero(), hits, {},
        JPH::SpecifiedObjectLayerFilter(layers::kMoving), Filter(byBody_));
    if (!hits.HadHit()) return;
    const glm::vec3 kick = (flat / distance) * (vehicle ? 6.f : 2.4f) + glm::vec3(0, .45f, 0);
    for (const auto& hit : hits.mHits) {
        auto& p = *byBody_.at(hit.mBodyID2.GetIndexAndSequenceNumber());
        if (p.knocked) continue; // compound vehicles can touch one fence more than once
        p.knocked = true;
        knocks_.push_back(p.rest);
        const auto high = glm::dvec3(p.rest) + glm::dvec3(0, .32 * p.spec.height, 0);
        world_.bodies().AddImpulse(p.body, toJolt(kMass * kick), toJoltPos(high));
    }
}

void Fences::blast(glm::vec3 at,float radius) {
    auto& bi=world_.bodies();
    for (auto& [k,panels]:cells_) for (auto& p:panels) {
        if (p.knocked) continue;
        const auto d=p.rest-at;
        const auto distance=glm::length(d);
        if (distance>=radius) continue;
        const auto push=glm::normalize(glm::vec3(d.x,3.f,d.z))*(kMass*(19.f-14.f*distance/radius));
        bi.AddImpulse(p.body,toJolt(push),toJoltPos(glm::dvec3(p.rest)+glm::dvec3(0,.24,0)));
    }
}

void Fences::update(glm::vec3 focus) {
    const JPH::BodyInterface& bi = world_.bodies();
    for (auto& [k, panels] : cells_)
        for (Panel& p : panels) {
            if (p.knocked || glm::distance(glm::vec2(p.rest.x, p.rest.z), glm::vec2(focus.x, focus.z)) > kDrawRange)
                continue;
            if (!bi.IsActive(p.body)) continue;
            const glm::vec3 at = toGlm(bi.GetCenterOfMassPosition(p.body));
            const JPH::Vec3 up = bi.GetRotation(p.body).RotateAxisY();
            p.knocked = glm::distance(at, p.rest) > 0.06f || up.GetY() < 0.995f;
            if (p.knocked) knocks_.push_back(at);
        }
}

void Fences::draws(glm::vec3 focus, std::vector<FenceDraw>& out, std::vector<FenceHole>& holes) const {
    const JPH::BodyInterface& bi = world_.bodies();
    for (const auto& [k, panels] : cells_)
        for (const Panel& p : panels) {
            if (!p.knocked || glm::distance(glm::vec2(p.rest.x, p.rest.z), glm::vec2(focus.x, focus.z)) > kDrawRange)
                continue;
            const JPH::Quat q = bi.GetRotation(p.body);
            FenceDraw d;
            d.length = length(p.spec), d.height = p.spec.height;
            d.windowId = p.spec.windowId, d.color = p.spec.color;
            d.origin = glm::dvec3(toGlm(bi.GetCenterOfMassPosition(p.body)));
            d.rot = glm::mat4_cast(glm::quat(q.GetW(), q.GetX(), q.GetY(), q.GetZ()));
            out.push_back(d);
            holes.push_back({glm::dvec3(p.spec.a), glm::dvec3(p.spec.b), p.spec.height});
        }
                                                           
    const glm::dvec3 f(focus);
    std::sort(holes.begin(), holes.end(), [&](const FenceHole& x, const FenceHole& y) {
        return glm::distance(x.a + x.b, 2.0 * f) < glm::distance(y.a + y.b, 2.0 * f);
    });
}

std::size_t Fences::count() const {
    std::size_t n = 0;
    for (const auto& [k, panels] : cells_) n += panels.size();
    return n;
}

}                   
