#include "anim/animator.hpp"
#include "anim/rig.hpp"

#include <doctest.h>

#include <cmath>

namespace {

const anim::Rig& robot() {
    static const anim::Rig rig = [] {
        std::string error;
        std::optional<anim::Rig> r = anim::loadGltf(TOWN_ASSET_DIR "/characters/RobotExpressive.glb", error);
        REQUIRE_MESSAGE(r, error);
        return *r;
    }();
    return rig;
}

// Bounds of the skinned mesh in character space for a pose.
void bounds(const anim::Rig& rig, const anim::Pose& pose, glm::vec3& lo, glm::vec3& hi) {
    std::vector<glm::mat4> skin;
    anim::skinMatrices(rig, anim::globals(rig, pose), glm::mat4(1.0f), skin);
    lo = glm::vec3(1e30f), hi = glm::vec3(-1e30f);
    for (const anim::SkinVertex& v : rig.vertices) {
        glm::mat4 m(0.0f);
        for (int k = 0; k < 4; ++k) m += v.weights[k] * skin[v.joints[k]];
        const glm::vec3 p(m * glm::vec4(v.pos, 1.0f));
        lo = glm::min(lo, p), hi = glm::max(hi, p);
    }
}

}  // namespace

TEST_CASE("robot: loads with its clips, fitted to 1.8 m standing on the origin") {
    const anim::Rig& rig = robot();
    CHECK(rig.vertices.size() > 1000);
    CHECK(rig.vertices.size() % 3 == 0);
    CHECK(rig.joints.size() < 256);
    for (const char* name : {"Idle", "Walking", "Running", "Jump", "Punch"}) {
        CAPTURE(name);
        CHECK(rig.clip(name) >= 0);
    }
    glm::vec3 lo, hi;
    bounds(rig, anim::restPose(rig), lo, hi);
    CHECK(lo.y == doctest::Approx(0.0f).epsilon(0.01));
    CHECK(hi.y == doctest::Approx(anim::kHeight).epsilon(0.01));
    CHECK(std::abs(lo.x + hi.x) < 0.05f);
}

TEST_CASE("clips: sampling loops, blends mix, masks keep the rest") {
    const anim::Rig& rig = robot();
    const anim::Clip& walk = rig.clips[std::size_t(rig.clip("Walking"))];
    anim::Pose a = anim::restPose(rig), b = a, c = a;
    anim::sample(walk, 0.1f, true, a);
    anim::sample(walk, 0.1f + walk.duration, true, b);
    anim::sample(walk, 0.5f, true, c);
    const int arm = rig.node("UpperArm.R"), leg = rig.node("UpperLeg.L");
    REQUIRE(arm >= 0);
    REQUIRE(leg >= 0);
    CHECK(glm::dot(a[std::size_t(leg)].r, b[std::size_t(leg)].r) == doctest::Approx(1.0f).epsilon(1e-4));
    CHECK(std::abs(glm::dot(a[std::size_t(leg)].r, c[std::size_t(leg)].r)) < 0.9999f);

    anim::Pose m = a;
    anim::blend(m, c, 1.0f, anim::subtreeMask(rig, arm));
    CHECK(std::abs(glm::dot(m[std::size_t(leg)].r, a[std::size_t(leg)].r)) == doctest::Approx(1.0f));
    CHECK(std::abs(glm::dot(m[std::size_t(arm)].r, c[std::size_t(arm)].r)) == doctest::Approx(1.0f));

    // Walking stays upright and in place (the controller moves the body).
    for (float t = 0.0f; t < walk.duration; t += 0.1f) {
        anim::Pose p = anim::restPose(rig);
        anim::sample(walk, t, true, p);
        glm::vec3 lo, hi;
        bounds(rig, p, lo, hi);
        CHECK(hi.y - lo.y > 1.5f);
        CHECK(std::abs(0.5f * (lo.z + hi.z)) < 0.5f);
    }
}

namespace {

void run(anim::Animator& a, const anim::MotionInput& in, float seconds) {
    for (float t = 0.0f; t < seconds; t += 1.0f / 60.0f) a.update(in, 1.0f / 60.0f);
}

}  // namespace

TEST_CASE("animator: idle, move, jump, fall and land") {
    anim::Animator a(robot());
    CHECK(a.state() == anim::Loco::Idle);
    anim::MotionInput in;
    in.speed = 5.0f;
    run(a, in, 0.5f);
    CHECK(a.state() == anim::Loco::Move);
    CHECK(a.runWeight() > 0.9f);
    in.speed = 1.5f;
    run(a, in, 1.0f);
    CHECK(a.runWeight() < 0.1f);

    in.onGround = false, in.verticalSpeed = 5.0f;
    run(a, in, 0.05f);
    CHECK(a.state() == anim::Loco::Jump);
    in.verticalSpeed = -3.0f;
    run(a, in, 0.5f);
    CHECK(a.state() == anim::Loco::Fall);
    in.onGround = true, in.verticalSpeed = 0.0f, in.speed = 0.0f;
    run(a, in, 0.05f);
    CHECK(a.state() == anim::Loco::Land);
    run(a, in, 0.5f);
    CHECK(a.state() == anim::Loco::Idle);

    // A short drop (a kerb) does not fall; a ledge does.
    in.onGround = false;
    run(a, in, 0.1f);
    CHECK(a.state() == anim::Loco::Idle);
    run(a, in, 0.3f);
    CHECK(a.state() == anim::Loco::Fall);
}

TEST_CASE("animator: crossfades are continuous, aiming raises the right arm only") {
    const anim::Rig& rig = robot();
    anim::Animator a(rig);
    run(a, {}, 1.0f);
    const int hand = rig.node("Palm2.R"), other = rig.node("Palm2.L");
    const auto at = [&](int node) { return glm::vec3(rig.fit * anim::globals(rig, a.pose())[std::size_t(node)][3]); };

    anim::MotionInput in;
    in.speed = 5.0f;
    glm::vec3 last = at(hand);
    for (int i = 0; i < 30; ++i) {  // no pops while idle fades into running
        a.update(in, 1.0f / 60.0f);
        CHECK(glm::length(at(hand) - last) < 0.3f);  // a pop jumps the whole difference (~1 m)
        last = at(hand);
    }

    in = {};
    run(a, in, 1.0f);
    const glm::vec3 down = at(hand), otherDown = at(other);
    in.arms = anim::Arms::Aiming;
    run(a, in, 0.5f);
    CHECK(a.aimWeight() > 0.95f);
    CHECK(at(hand).y > down.y + 0.2f);
    CHECK(glm::length(at(other) - otherDown) < 0.15f);

    std::vector<glm::mat4> joints;
    a.skin(0.0f, joints);
    CHECK(int(joints.size()) == a.joints());
    CHECK(anim::Animator::itemMesh(a.joints() - 1).size() % 3 == 0);
}

TEST_CASE("animator: knocked down lies low, gets up, walks on; the body paint is tintable") {
    const anim::Rig& rig = robot();
    anim::Animator a(rig);
    anim::MotionInput in;
    in.speed = 1.4f;
    run(a, in, 1.0f);
    glm::vec3 lo, hi;
    bounds(rig, a.pose(), lo, hi);
    const float standing = hi.y;
    in.act = anim::Act::Down;
    run(a, in, 3.0f);
    CHECK(a.state() == anim::Loco::Down);
    bounds(rig, a.pose(), lo, hi);
    CHECK(hi.y < 0.6f * standing);
    in.act = anim::Act::GetUp;
    run(a, in, 1.5f);
    CHECK(a.state() == anim::Loco::GetUp);
    in.act = anim::Act::None;
    run(a, in, 1.0f);
    CHECK(a.state() == anim::Loco::Move);
    bounds(rig, a.pose(), lo, hi);
    CHECK(hi.y > 0.9f * standing);

    int painted = 0;
    for (const anim::SkinVertex& v : rig.vertices) painted += v.material == Material::CarPaint;
    CHECK(painted > int(rig.vertices.size()) / 10);
    CHECK(rig.paint != glm::vec3(1.0f));
}
