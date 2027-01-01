#include "physics.hpp"
#include "hedge_contact.hpp"

#include <Jolt/Core/Factory.h>
#include <Jolt/Physics/Body/BodyFilter.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/CylinderShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>
#include <Jolt/Physics/Collision/ShapeCast.h>
#include <Jolt/Physics/Collision/ContactListener.h>
#include <Jolt/Physics/PhysicsSettings.h>
#include <Jolt/RegisterTypes.h>

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <mutex>
#include <utility>

namespace phys {

namespace {

                                                                                              
// Jolt's default debug trace trips a breakpoint even for recoverable
// diagnostics such as a fallback partition of coincident triangles.
void logPhysics(const char* format,...) {
    std::va_list args;
    va_start(args,format);
    std::vfprintf(stderr,format,args);
    va_end(args);
    std::fputc('\n',stderr);
}

void registerJolt() {
    static std::once_flag once;
    std::call_once(once, [] {
        JPH::Trace=logPhysics;
        JPH::RegisterDefaultAllocator();
        JPH::Factory::sInstance = new JPH::Factory();
        JPH::RegisterTypes();
    });
}

                                                                     
class BroadPhaseLayers final : public JPH::BroadPhaseLayerInterface {
public:
    JPH::uint GetNumBroadPhaseLayers() const override { return 2; }
    JPH::BroadPhaseLayer GetBroadPhaseLayer(JPH::ObjectLayer layer) const override {
        return JPH::BroadPhaseLayer(layer == layers::kStatic || layer == layers::kHedge ? 0 : 1);
    }
#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
    const char* GetBroadPhaseLayerName(JPH::BroadPhaseLayer layer) const override {
        return layer.GetValue() == layers::kStatic ? "static" : "moving";
    }
#endif
};

                                                                                 
class ObjectVsBroadPhase final : public JPH::ObjectVsBroadPhaseLayerFilter {
public:
    bool ShouldCollide(JPH::ObjectLayer a, JPH::BroadPhaseLayer b) const override {
        return (a != layers::kStatic && a != layers::kHedge) || b.GetValue() != 0;
    }
};
class ObjectPairs final : public JPH::ObjectLayerPairFilter {
public:
    bool ShouldCollide(JPH::ObjectLayer a, JPH::ObjectLayer b) const override {
        if (a > b) std::swap(a, b);
        using namespace layers;
        if (b == kHedge) return a == kMoving || a == kLimb;
        if (a == kPeople || b == kPeople) return b == kPlayer;
        if (a == kStatic && b == kStatic) return false;
        if (a == kWheel || b == kWheel) return a != kLimb && b != kLimb && a != kPlayer && b != kPlayer;
        if (a == kPlayer || b == kPlayer) return a != kPlayer || b != kPlayer;
        return true;
    }
};

}              

                                                                        
struct World::Crashes final : public JPH::ContactListener {
    struct Press { JPH::BodyID id; HedgeContact contact; };
    std::vector<Press> presses;

    bool hedge(const JPH::Body& a,const JPH::Body& b,const JPH::ContactManifold& m) {
        const bool first=a.GetObjectLayer()==layers::kHedge;
        if (!first && b.GetObjectLayer()!=layers::kHedge) return false;
        const auto& body=first ? b : a;
        if (!body.IsDynamic() || (body.GetUserData()&tag::kKind)==tag::kFence) return true;
        const auto n=toGlm(m.mWorldSpaceNormal)*(first ? 1.f : -1.f);
        std::lock_guard lock(mutex);
        auto it=std::find_if(presses.begin(),presses.end(),[&](const auto& p){return p.id==body.GetID();});
        if (it==presses.end()) it=presses.insert(it,{body.GetID(),{}});
        it->contact.press(n,m.mPenetrationDepth,toGlm(body.GetLinearVelocity()));
        return true;
    }

    void OnContactPersisted(const JPH::Body& a,const JPH::Body& b,const JPH::ContactManifold& m,
                            JPH::ContactSettings&) override { hedge(a,b,m); }

    void OnContactAdded(const JPH::Body& a, const JPH::Body& b, const JPH::ContactManifold& m,
                        JPH::ContactSettings& settings) override {
        if (hedge(a,b,m)) return;
        const std::uint64_t ka = a.GetUserData() & tag::kKind, kb = b.GetUserData() & tag::kKind;
        // A strike far out on a wing can go almost entirely into yaw.
        // Measure the closing speed at the contact before Jolt resolves it.
        if ((ka==tag::kAircraft && kb==tag::kPost) || (kb==tag::kAircraft && ka==tag::kPost)) {
            const bool first=ka==tag::kAircraft;
            const auto& plane=first ? a : b;
            const auto point=first ? m.GetWorldSpaceContactPointOn1(0) : m.GetWorldSpaceContactPointOn2(0);
            const float speed=plane.GetPointVelocity(point).Dot(m.mWorldSpaceNormal)*(first ? 1.f : -1.f);
            if (speed>kCrashSpeed) {
                std::lock_guard lock(mutex);
                strikes.emplace_back(plane.GetID(),speed);
            }
            return;
        }
        const bool carA = ka == tag::kCar, carB = kb == tag::kCar;
        // The infantry capsules are kinematic so a pedestrian cannot
        // push them. A vehicle hitting one at speed must not resolve the
        // soldier as an infinite-mass wall. Defer roster changes to Play.
        if ((carA && kb==tag::kMilitary) || (carB && ka==tag::kMilitary)) {
            const auto& car=carA ? a : b;
            const auto target=(carA ? b : a).GetUserData();
            if ((target&tag::kFootTroop) && !car.IsStatic() &&
                (a.GetLinearVelocity()-b.GetLinearVelocity()).Dot(m.mWorldSpaceNormal)>=kCrashSpeed) {
                settings.mIsSensor=true;
                std::lock_guard lock(mutex);
                troops.push_back({car.GetID(),std::uint32_t(target)});
            }
            return;
        }
        const bool hardA = carA || a.IsStatic() || ka == tag::kAircraft;
        const bool hardB = carB || b.IsStatic() || kb == tag::kAircraft;
        if (!(carA && hardB) && !(carB && hardA)) return;
        const JPH::Vec3 n = m.mWorldSpaceNormal;
        if ((a.IsStatic() || b.IsStatic()) && std::abs(n.GetY()) > 0.6f) return;                        
        const float speed = (a.GetLinearVelocity() - b.GetLinearVelocity()).Dot(n);
        if (speed < kCrashSpeed) return;
        std::lock_guard lock(mutex);
        if (carA) list.push_back({a.GetID(), b.GetID(), toGlm(n), speed});
        else list.push_back({b.GetID(), a.GetID(), -toGlm(n), speed});
    }
    std::mutex mutex;
    std::vector<Crash> list;
    std::vector<std::pair<JPH::BodyID,float>> strikes;
    std::vector<TroopHit> troops;
};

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
    system_->Init(65536, 0, 65536, 16384, layers_->broadPhase, layers_->objectVsBroadPhase,
                  layers_->pairs);
    crashes_ = std::make_unique<Crashes>();
    system_->SetContactListener(crashes_.get());
}

World::~World() { system_->SetContactListener(nullptr); }

std::vector<World::TroopHit> World::takeTroopHits() {
    return std::exchange(crashes_->troops, {});
}

std::vector<Crash> World::takeCrashes() {
    std::lock_guard lock(crashes_->mutex);
    return std::exchange(crashes_->list, {});
}

std::uint64_t World::userData(JPH::BodyID id) const { return system_->GetBodyInterfaceNoLock().GetUserData(id); }

bool World::castRay(glm::vec3 from, glm::vec3 dir, float maxDist, JPH::BodyID& body, glm::vec3& point) const {
    const JPH::RRayCast ray(toJoltPos(glm::dvec3(from)), toJolt(dir * maxDist));
    JPH::RayCastResult hit;
    if (!system_->GetNarrowPhaseQuery().CastRay(ray, hit)) return false;
    body = hit.mBodyID;
    point = from + dir * maxDist * hit.mFraction;
    return true;
}

bool World::sweepRound(glm::dvec3 from, glm::dvec3 to, JPH::BodyID ignore,
                       JPH::BodyID& body, glm::dvec3& point) const {
    const JPH::RRayCast ray(toJoltPos(from), toJolt(glm::vec3(to - from)));
    JPH::RayCastResult hit;
    const JPH::IgnoreSingleBodyFilter skip(ignore);
    if (!system_->GetNarrowPhaseQuery().CastRay(ray, hit, {}, {}, skip)) return false;
    body = hit.mBodyID;
    point = glm::mix(from, to, double(hit.mFraction));
    return true;
}

int World::due(float dt) {
    clock_ += dt;
    int n = 0;
    while (clock_ >= kStep && n < kMaxSteps) clock_ -= kStep, ++n;
    if (n == kMaxSteps) clock_ = std::fmod(clock_, kStep);
    return n;
}

// The simulation thread reads contacts only between completed physics steps.
float World::postStrike(JPH::BodyID id) const {
    float speed=0;
    for (const auto& [body,closing]:crashes_->strikes)
        if (body==id) speed=std::max(speed,closing);
    return speed;
}

void World::step() {
    crashes_->strikes.clear();
    system_->Update(kStep, 1, temp_.get(), jobs_.get());
    for (const auto& p:crashes_->presses)
        if (p.contact.acceleration!=glm::vec3(0.f))
            bodies().AddLinearVelocity(p.id,toJolt(kStep*p.contact.acceleration));
    crashes_->presses.clear();
}

std::vector<JPH::BodyID> World::addStatic(const gen::CellColliders& c, std::vector<std::vector<JPH::BodyID>>* buildings) {
    std::vector<JPH::BodyID> ids;
    JPH::BodyInterface& bi = bodies();
    const glm::dvec2 o = grid::cellOrigin(c.cell);
    const JPH::RVec3 origin(o.x, 0.0, o.y);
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
    for (std::size_t i=0;i<c.boxes.size();++i) {
        const auto& b=c.boxes[i];
        const JPH::Quat turn = JPH::Quat::sRotation(JPH::Vec3::sAxisY(),
                                                    std::atan2(b.forward.x, b.forward.y));
        // The first box per building represents its removable shell. Keep
        // a single body and its stable index even for triangular parcels,
        // so opening a door or blowing a hole retires the whole hull.
        const auto shape=[&]() -> JPH::RefConst<JPH::Shape> {
            if (i<c.buildings.size() && c.buildings[i].outline.angular()) {
                const auto half=glm::vec2(b.half.x,b.half.z);
                JPH::Array<JPH::Vec3> points;
                for (auto v:c.buildings[i].outline.ring(-half,half))
                    for (float y:{-b.half.y,b.half.y}) points.emplace_back(v.x,y,v.y);
                auto hull=JPH::ConvexHullShapeSettings(std::move(points),.018f).Create();
                if (hull.IsValid()) return hull.Get();
            }
            const float radius=std::min(JPH::cDefaultConvexRadius,.9f*std::min({b.half.x,b.half.y,b.half.z}));
            return new JPH::BoxShape(toJolt(b.half),radius);
        };
        JPH::BodyCreationSettings s(shape(),origin+toJolt(b.centre),turn,JPH::EMotionType::Static,layers::kStatic);
        s.mFriction = World::kGroundFriction;
        ids.push_back(bi.CreateAndAddBody(s, JPH::EActivation::DontActivate));
    }
    if (buildings) {
        const auto start = ids.size()-c.boxes.size();
        buildings->assign(c.buildings.size(),{});
        for (std::size_t i = 0; i < c.buildings.size(); ++i) (*buildings)[i].push_back(ids[start+i]);
        for (const auto& [tower,index] : c.towerSections) (*buildings)[tower].push_back(ids[start+index]);
    }
    if (!c.posts.empty()) {                              
        JPH::StaticCompoundShapeSettings posts;
        for (const gen::ColliderPost& p : c.posts) {
            const float half = 0.5f * p.height;
            posts.AddShape(toJolt(p.base + glm::vec3(0.0f, half - 0.2f, 0.0f)), JPH::Quat::sIdentity(),
                           new JPH::CylinderShapeSettings(half, p.radius, std::min(0.05f, 0.5f * p.radius)));
        }
        const JPH::ShapeSettings::ShapeResult r = posts.Create();
        if (r.IsValid()) {
            JPH::BodyCreationSettings s(r.Get(), origin, JPH::Quat::sIdentity(), JPH::EMotionType::Static,
                                        layers::kStatic);
            s.mFriction = World::kGroundFriction;
            s.mUserData = tag::kPost;
            ids.push_back(bi.CreateAndAddBody(s, JPH::EActivation::DontActivate));
        }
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

float World::sphereCast(glm::dvec3 from, glm::vec3 dir, float maxDist, float radius, bool cars,
                        JPH::BodyID ignore) const {
    struct Layers final : JPH::ObjectLayerFilter {
        bool cars = false;
        bool ShouldCollide(JPH::ObjectLayer l) const override {
            return l == layers::kStatic || (cars && l == layers::kMoving);
        }
    } layersHit;
    layersHit.cars = cars;
    const JPH::IgnoreSingleBodyFilter notIgnored(ignore);
    JPH::SphereShape sphere(radius);
    sphere.SetEmbedded();
    const JPH::RShapeCast cast(&sphere, JPH::Vec3::sReplicate(1.0f),
                               JPH::RMat44::sTranslation(toJoltPos(from)), toJolt(dir * maxDist));
    JPH::ShapeCastSettings settings;
    JPH::ClosestHitCollisionCollector<JPH::CastShapeCollector> hit;
    // Jolt computes the shape pair in float coordinates relative to this
    // offset. Anchor to the probe so a distant oblique wall does not jump
    // by several tenths of a metre between casts.
    system_->GetNarrowPhaseQuery().CastShape(cast,settings,toJoltPos(from),hit,{},layersHit,notIgnored);
    return hit.HadHit() ? hit.mHit.mFraction * maxDist : maxDist;
}

float World::groundBelow(double x, double z, float yTop, float yBottom) const {
    const JPH::RRayCast ray(JPH::RVec3(x, yTop, z), JPH::Vec3(0.0f, yBottom - yTop, 0.0f));
    JPH::RayCastResult hit;
    if (!system_->GetNarrowPhaseQuery().CastRay(
            ray, hit, JPH::SpecifiedBroadPhaseLayerFilter(JPH::BroadPhaseLayer(layers::kStatic)),
            JPH::SpecifiedObjectLayerFilter(layers::kStatic)))
        return yBottom;
    return yTop + (yBottom - yTop) * hit.mFraction;
}

}                   

void phys::World::relocate(JPH::BodyID id, glm::dvec3 at, float yaw, glm::vec3 velocity,float pitch) {


    auto* body = system_->GetBodyLockInterfaceNoLock().TryGetBody(id);
    body->ResetForce();
    body->ResetTorque();
    const auto upright=JPH::Quat::sRotation(JPH::Vec3::sAxisY(),yaw)*JPH::Quat::sRotation(JPH::Vec3::sAxisX(),pitch);
    bodies().SetPositionRotationAndVelocity(id, toJoltPos(at), upright, toJolt(velocity), JPH::Vec3::sZero());
}
