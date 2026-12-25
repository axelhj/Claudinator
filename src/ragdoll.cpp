#include "ragdoll.hpp"

#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Constraints/HingeConstraint.h>
#include <Jolt/Physics/Constraints/SwingTwistConstraint.h>
#include <Jolt/Skeleton/Skeleton.h>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <atomic>
#include <cmath>

namespace phys {

namespace {

using namespace anim::bone;

struct PartDef {
    int bone, parent;
    const char* name;
};
constexpr PartDef kDefs[Ragdoll::kParts] = {
    {Hips, -1, "pelvis"},      {Spine, 0, "chest"},       {Head, 1, "head"},
    {UpperArmL, 1, "arm.l"},   {LowerArmL, 3, "fore.l"},  {UpperArmR, 1, "arm.r"},
    {LowerArmR, 5, "fore.r"},  {UpperLegL, 0, "thigh.l"}, {LowerLegL, 7, "shin.l"},
    {UpperLegR, 0, "thigh.r"}, {LowerLegR, 9, "shin.r"}};

JPH::Mat44 toJolt(const glm::mat4& m) {
    JPH::Mat44 r;
    for (int c = 0; c < 4; ++c) r.SetColumn4(c, JPH::Vec4(m[c][0], m[c][1], m[c][2], m[c][3]));
    return r;
}

glm::mat4 toGlm(const JPH::RMat44& m, glm::dvec3 origin) {
    glm::mat4 r;
    for (int c = 0; c < 3; ++c) r[c] = {phys::toGlm(m.GetColumn3(c)), 0.0f};
    r[3] = {glm::vec3(phys::fromJoltPos(m.GetTranslation()) - origin), 1.0f};
    return r;
}

                                                         
JPH::Ref<JPH::Shape> capsule(glm::vec3 a, glm::vec3 b, float r) {
    const glm::vec3 d = b - a;
    const float len = glm::length(d);
    const glm::quat turn(glm::vec3(0, 1, 0), d / len);
    return JPH::RotatedTranslatedShapeSettings(phys::toJolt(d * 0.5f), JPH::Quat(turn.x, turn.y, turn.z, turn.w),
                                               new JPH::CapsuleShape(std::max(0.5f * len - r, 0.01f), r))
        .Create()
        .Get();
}

JPH::Ref<JPH::Shape> offsetShape(glm::vec3 offset, JPH::Shape* shape) {
    return JPH::RotatedTranslatedShapeSettings(phys::toJolt(offset), JPH::Quat::sIdentity(), shape).Create().Get();
}

JPH::Ref<JPH::TwoBodyConstraintSettings> swing(glm::vec3 at, glm::vec3 twist, float normalCone, float planeCone,
                                               float twistLimit) {
    auto* s = new JPH::SwingTwistConstraintSettings;
    s->mPosition1 = s->mPosition2 = JPH::RVec3(at.x, at.y, at.z);
    s->mTwistAxis1 = s->mTwistAxis2 = phys::toJolt(glm::normalize(twist));
    const glm::vec3 plane = glm::normalize(glm::cross(twist, glm::vec3(0, 0, 1)));
    s->mPlaneAxis1 = s->mPlaneAxis2 = phys::toJolt(plane);
    s->mNormalHalfConeAngle = normalCone;
    s->mPlaneHalfConeAngle = planeCone;
    s->mTwistMinAngle = -twistLimit;
    s->mTwistMaxAngle = twistLimit;
    return s;
}

                                                                                
JPH::Ref<JPH::TwoBodyConstraintSettings> hinge(glm::vec3 at, float lo, float hi) {
    auto* s = new JPH::HingeConstraintSettings;
    s->mPoint1 = s->mPoint2 = JPH::RVec3(at.x, at.y, at.z);
    s->mHingeAxis1 = s->mHingeAxis2 = JPH::Vec3::sAxisX();
    s->mNormalAxis1 = s->mNormalAxis2 = -JPH::Vec3::sAxisY();
    s->mLimitsMin = lo;
    s->mLimitsMax = hi;
    return s;
}

std::atomic<JPH::CollisionGroup::GroupID> gNextGroup{1};

}              

Ragdoll::Ragdoll(World& world, const anim::Rig& rig, const anim::Build& build, const std::vector<glm::mat4>& nodes,
                 glm::vec3 velocity, std::uint64_t tag, glm::dvec3 origin)
    : world_(world), rig_(rig) {
    const auto j = anim::humanJoints(build);
    const float s = build.height / 1.8f, w = s * std::sqrt(build.girth);
    JPH::Ref<JPH::Skeleton> skeleton = new JPH::Skeleton;
    JPH::Ref<JPH::RagdollSettings> settings = new JPH::RagdollSettings;
    settings->mSkeleton = skeleton;
    settings->mParts.resize(kParts);
    for (int i = 0; i < kParts; ++i) {
        const PartDef& d = kDefs[i];
        skeleton->AddJoint(d.name, d.parent);
        const glm::vec3 a = j[std::size_t(d.bone)];
        JPH::Ref<JPH::Shape> shape;
        switch (d.bone) {
            case Hips: shape = offsetShape({0.0f, -0.005f, 0.0f}, new JPH::BoxShape(JPH::Vec3(0.13f * w, 0.08f * s, 0.095f * w))); break;
            case Spine: {
                const float half = 0.5f * (j[Neck].y - j[Spine].y);
                shape = offsetShape({0.0f, half, 0.0f}, new JPH::BoxShape(JPH::Vec3(0.14f * w, half, 0.095f * w)));
                break;
            }
            case Head: shape = offsetShape({0.0f, 0.05f * build.height, -0.005f}, new JPH::SphereShape(0.1f * s)); break;
            case UpperArmL: case UpperArmR: shape = capsule({0, 0, 0}, j[std::size_t(d.bone + 1)] - a, 0.045f * s); break;
            case LowerArmL: case LowerArmR:
                shape = capsule({0, 0, 0}, j[std::size_t(d.bone + 1)] - a + glm::vec3(0.0f, -0.09f * s, 0.0f), 0.04f * s);
                break;
            case UpperLegL: case UpperLegR: shape = capsule({0, 0, 0}, j[std::size_t(d.bone + 1)] - a, 0.075f * w); break;
            default: shape = capsule({0, 0, 0}, j[std::size_t(d.bone + 1)] - a, 0.055f * s); break;
        }
        JPH::RagdollSettings::Part& p = settings->mParts[std::size_t(i)];
        p.SetShape(shape);
        p.mPosition = JPH::RVec3(a.x, a.y, a.z);
        p.mMotionType = JPH::EMotionType::Dynamic;
        p.mObjectLayer = layers::kLimb;
        p.mFriction = 0.7f;
        p.mUserData = tag | std::uint64_t(i);
        p.mLinearDamping = 0.1f;
        p.mAngularDamping = 0.4f;
        switch (d.bone) {
            case Hips: break;
            case Spine: p.mToParent = swing(a, {0, 1, 0}, 0.35f, 0.5f, 0.4f); break;
            case Head: p.mToParent = swing(a, {0, 1, 0}, 0.6f, 0.6f, 0.8f); break;
            case UpperArmL: case UpperArmR: p.mToParent = swing(a, j[std::size_t(d.bone + 1)] - a, 1.4f, 1.4f, 0.8f); break;
            case LowerArmL: case LowerArmR: p.mToParent = hinge(a, -0.05f, 2.4f); break;
            case UpperLegL: case UpperLegR: p.mToParent = swing(a, j[std::size_t(d.bone + 1)] - a, 1.0f, 0.7f, 0.4f); break;
            default: p.mToParent = hinge(a, -2.4f, 0.05f); break;          
        }
    }
    skeleton->CalculateParentJointIndices();
    settings->Stabilize();
    settings->DisableParentChildCollisions();
    settings->CalculateBodyIndexToConstraintIndex();
    ragdoll_ = settings->CreateRagdoll(gNextGroup++, tag, &world.system());
    ragdoll_->AddToPhysicsSystem(JPH::EActivation::Activate);
    JPH::Mat44 pose[kParts];
    for (int i = 0; i < kParts; ++i) pose[i] = toJolt(nodes[std::size_t(kDefs[i].bone)]);
    ragdoll_->SetPose(toJoltPos(origin), pose);
    JPH::BodyInterface& bi = world.bodies();
    for (const JPH::BodyID id : ragdoll_->GetBodyIDs()) bi.SetLinearVelocity(id, phys::toJolt(velocity));
}

Ragdoll::~Ragdoll() { ragdoll_->RemoveFromPhysicsSystem(); }

void Ragdoll::nodes(std::vector<glm::mat4>& out, glm::dvec3 origin) const {
    out.assign(rig_.nodes.size(), glm::mat4(1.0f));
    int driven[Count];
    std::fill(std::begin(driven), std::end(driven), -1);
    for (int i = 0; i < kParts; ++i) driven[kDefs[i].bone] = i;
    const JPH::BodyInterface& bi = world_.system().GetBodyInterfaceNoLock();
    for (std::size_t n = 0; n < out.size(); ++n) {
        const int part = n < std::size_t(Count) ? driven[n] : -1;
        if (part >= 0) {
            out[n] = toGlm(bi.GetWorldTransform(ragdoll_->GetBodyID(part)),origin);
            continue;
        }
        const int parent = rig_.nodes[n].parent;
        if (parent >= 0) out[n] = out[std::size_t(parent)] * glm::translate(glm::mat4(1.0f), rig_.nodes[n].rest.t);
    }
                                                
    out[Root] = out[Hips] * glm::translate(glm::mat4(1.0f), -rig_.nodes[Hips].rest.t);
}

glm::vec3 Ragdoll::hips() const { return glm::vec3(preciseHips()); }

glm::dvec3 Ragdoll::preciseHips() const {
    return phys::fromJoltPos(world_.system().GetBodyInterfaceNoLock().GetPosition(ragdoll_->GetBodyID(0)));
}

bool Ragdoll::resting() const {
    const JPH::BodyInterface& bi = world_.system().GetBodyInterfaceNoLock();
    for (const JPH::BodyID id : ragdoll_->GetBodyIDs()) {
        if (!bi.IsActive(id)) continue;
        if (bi.GetLinearVelocity(id).Length() > 0.3f || bi.GetAngularVelocity(id).Length() > 1.0f) return false;
    }
    return true;
}

bool Ragdoll::faceUp() const {
    const JPH::BodyInterface& bi = world_.system().GetBodyInterfaceNoLock();
    const JPH::Vec3 front = bi.GetRotation(ragdoll_->GetBodyID(1)) * JPH::Vec3(0.0f, 0.0f, -1.0f);
    return front.GetY() > 0.0f;
}

anim::Pose Ragdoll::standFrame(float groundY, glm::vec3& feet, float& yaw, glm::dvec3 origin) const {
    std::vector<glm::mat4> g;
    nodes(g,origin);
    const glm::vec3 hip(g[Hips][3]), head(g[Head][3]);
    glm::vec2 d(head.x - hip.x, head.z - hip.z);
    d = glm::length(d) > 1e-4f ? glm::normalize(d) : glm::vec2(0.0f, 1.0f);
    yaw = faceUp() ? std::atan2(-d.x, d.y) : std::atan2(d.x, -d.y);
    feet = {hip.x, groundY, hip.z};
    const glm::mat4 frame = glm::translate(glm::mat4(1.0f), feet) * glm::rotate(glm::mat4(1.0f), -yaw, glm::vec3(0, 1, 0));
    anim::Pose pose(g.size());
    for (std::size_t n = 0; n < g.size(); ++n) {
        const int parent = rig_.nodes[n].parent;
        const glm::mat4 local = glm::inverse(parent >= 0 ? g[std::size_t(parent)] : frame) * g[n];
        pose[n].t = glm::vec3(local[3]);
        pose[n].r = glm::normalize(glm::quat_cast(glm::mat3(local)));
    }
    return pose;
}

int Ragdoll::part(JPH::BodyID id) const {
    const JPH::Array<JPH::BodyID>& ids = ragdoll_->GetBodyIDs();
    for (std::size_t i = 0; i < ids.size(); ++i)
        if (ids[i] == id) return int(i);
    return -1;
}

int Ragdoll::nearest(glm::vec3 p) const {
    const JPH::BodyInterface& bi = world_.system().GetBodyInterfaceNoLock();
    int best = 0;
    float bestD = 1e30f;
    for (int i = 0; i < kParts; ++i) {
        const float d = glm::distance(phys::toGlm(bi.GetCenterOfMassPosition(ragdoll_->GetBodyID(i))), p);
        if (d < bestD) bestD = d, best = i;
    }
    return best;
}

void Ragdoll::push(int part, glm::vec3 impulse) {
    world_.bodies().AddImpulse(ragdoll_->GetBodyID(part), phys::toJolt(impulse));
}

void Ragdoll::tumble(glm::vec3 omega) {
    auto& bodies = world_.bodies();
    const auto pivot = preciseHips();
    for (const auto id : ragdoll_->GetBodyIDs()) {
        const glm::vec3 radius(fromJoltPos(bodies.GetCenterOfMassPosition(id)) - pivot);
        bodies.SetAngularVelocity(id, toJolt(omega));
        bodies.SetLinearVelocity(id, bodies.GetLinearVelocity(id) + toJolt(glm::cross(omega, radius)));
    }
}

float Ragdoll::fallSpeed() const {
    // Average over the body so a rotating leg alone cannot trigger impact damage.
    float speed = 0;
    for (const auto id : ragdoll_->GetBodyIDs()) speed -= world_.bodies().GetLinearVelocity(id).GetY();
    return speed / kParts;
}

void Ragdoll::pushAll(glm::vec3 velocityChange) {
    JPH::BodyInterface& bi = world_.bodies();
    for (const JPH::BodyID id : ragdoll_->GetBodyIDs())
        bi.SetLinearVelocity(id, bi.GetLinearVelocity(id) + phys::toJolt(velocityChange));
}

}                   
