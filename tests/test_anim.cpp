#include "anim/animator.hpp"
#include "anim/human_mesh.hpp"
#include "anim/rig.hpp"

#include <doctest.h>

#include <cmath>

namespace {

const anim::Rig& person() {                                                 
    static const anim::Rig rig = [] {
        const anim::Look look = anim::randomLook(3, anim::Sex::Male);
        anim::Rig r = anim::humanRig(look.build);
        r.vertices = anim::humanMesh(look);
        return r;
    }();
    return rig;
}

                                                            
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

}              

TEST_CASE("clips: sampling loops, blends mix, masks keep the rest") {
    const anim::Rig& rig = person();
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

}              

TEST_CASE("animator: idle, move, jump, fall and land") {
    anim::Animator a(person());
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
    const int before = a.footfalls();
    in.onGround = true, in.verticalSpeed = 0.0f, in.speed = 0.0f;
    run(a, in, 0.05f);
    CHECK(a.state() == anim::Loco::Land);
    CHECK(a.footfalls() == before + 1);                          
    run(a, in, 0.5f);
    CHECK(a.state() == anim::Loco::Idle);

                                                         
    in.onGround = false;
    run(a, in, 0.1f);
    CHECK(a.state() == anim::Loco::Idle);
    run(a, in, 0.3f);
    CHECK(a.state() == anim::Loco::Fall);
}

TEST_CASE("animator: crossfades are continuous, aiming raises the right arm only") {
    const anim::Rig& rig = person();
    anim::Animator a(rig);
    run(a, {}, 1.0f);
    const int hand = rig.node("Hand.R"), other = rig.node("Hand.L");
    const auto at = [&](int node) { return glm::vec3(anim::globals(rig, a.pose())[std::size_t(node)][3]); };

    anim::MotionInput in;
    in.speed = 5.0f;
    glm::vec3 last = at(hand);
    for (int i = 0; i < 30; ++i) {                                          
        a.update(in, 1.0f / 60.0f);
        CHECK(glm::length(at(hand) - last) < 0.3f);                                            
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

TEST_CASE("animator: skyward flare aim elevates the wrist and the launcher together") {
    const auto& rig=person();
    anim::Animator a(rig);
    anim::MotionInput in;
    in.arms=anim::Arms::Aiming;
    run(a,in,.6f);
    const auto wrist=rig.node("Hand.R");
    const auto hand=[&] { return anim::globals(rig,a.pose())[std::size_t(wrist)][3].y; };
    const float level=hand();
    in.weaponPitch=1.27f;
    run(a,in,.6f);
    CHECK(hand()>level+.32f);
    std::vector<glm::mat4> joints;
    a.skin(.7f,joints);
    CHECK(-joints.back()[2].y==doctest::Approx(std::sin(in.weaponPitch)).epsilon(.001));
}

TEST_CASE("animator: knocked down lies low, gets up, walks on") {
    const anim::Rig& rig = person();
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

}

TEST_CASE("animator: a footfall at each heel strike, two a stride, none standing or in the air") {
    anim::Animator a(person());
    anim::MotionInput in;
    in.speed = anim::Animator::kWalkSpeed;
    run(a, in, 1.0f);
    const float stride = person().clips[std::size_t(person().clip("Walking"))].duration;
    int n = a.footfalls();
    run(a, in, 4.0f * stride);
    CHECK(std::abs(a.footfalls() - n - 8) <= 1);
    in.speed = 0.0f;
    run(a, in, 1.0f);
    n = a.footfalls();
    run(a, in, 2.0f);
    CHECK(a.footfalls() == n);             
}
TEST_CASE("animator: a jump is a lunge, its pose following the vertical speed") {
    const anim::Rig& rig = person();
    anim::Animator a(rig);
    const auto foot = [&](const char* name) {
        return glm::vec3(anim::globals(rig, a.pose())[std::size_t(rig.node(name))][3]);
    };
    anim::MotionInput in;
    in.onGround = false, in.verticalSpeed = 5.0f, in.speed = 4.0f;
    run(a, in, 0.4f);
    REQUIRE(a.state() == anim::Loco::Fall);
    in.verticalSpeed = 0.0f;            
    run(a, in, 0.5f);
    const glm::vec3 topL = foot("Foot.L"), topR = foot("Foot.R");
    CHECK(topR.z - topL.z > 0.5f);                                                              
    CHECK(topR.y > topL.y);                                                                      
    in.verticalSpeed = -5.0f;                                                       
    run(a, in, 0.5f);
    CHECK(foot("Foot.L").y < topL.y - 0.1f);
    CHECK(foot("Foot.R").z - foot("Foot.L").z > 0.4f);
}

TEST_CASE("equipped knife points forward and upward instead of sideways") {
    anim::Animator animator(person());
    anim::MotionInput input;
    input.arms = anim::Arms::Equipped;
    input.weaponKnife = true;
    run(animator, input, 1.0f);
    std::vector<glm::mat4> joints;
    animator.skin(0, joints);
    const auto blade = glm::normalize(glm::vec3(joints.back() * glm::vec4(0, 0, -1, 0)));
    CHECK(std::abs(blade.x) < .001f);
    CHECK(blade.y > .3f);
    CHECK(blade.z < -.5f);
}
