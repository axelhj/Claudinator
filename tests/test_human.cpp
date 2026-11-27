#include "anim/human.hpp"

#include <doctest.h>

#include <cmath>

namespace {

glm::vec3 at(const anim::Rig& rig, const anim::Pose& p, int b) {
    return glm::vec3(anim::globals(rig, p)[std::size_t(b)][3]);
}

anim::Pose sampled(const anim::Rig& rig, const char* clip, float t) {
    anim::Pose p = anim::restPose(rig);
    anim::sample(rig.clips[std::size_t(rig.clip(clip))], t, true, p);
    return p;
}

}  // namespace

TEST_CASE("human rig: proportions, bind pose and clips") {
    for (const anim::Build b : {anim::Build{anim::Sex::Male, 1.85f, 1.0f}, anim::Build{anim::Sex::Female, 1.65f, 0.9f}}) {
        const anim::Rig rig = anim::humanRig(b);
        CHECK(rig.nodes.size() == std::size_t(anim::bone::Count));
        CHECK(rig.joints.size() == rig.nodes.size());
        for (const char* name : {"Idle", "Walking", "Running", "Jump", "Aim", "Death"}) {
            CAPTURE(name);
            CHECK(rig.clip(name) >= 0);
        }
        CHECK(rig.node("Hand.R") == anim::bone::HandR);
        CHECK(rig.node("Shoulder.R") == anim::bone::ShoulderR);
        const anim::Pose rest = anim::restPose(rig);
        const auto j = anim::humanJoints(b);
        for (int i = 0; i < anim::bone::Count; ++i)
            CHECK(glm::length(at(rig, rest, i) - j[std::size_t(i)]) < 1e-5f);
        CHECK(j[anim::bone::HandR].x > 0.0f);  // the right is +x (facing -z)
        CHECK(j[anim::bone::Head].y > 0.85f * b.height);
        CHECK(j[anim::bone::UpperLegL].y == doctest::Approx(0.5f * b.height));
    }
}

TEST_CASE("human clips: feet planted by IK, upright and calm while walking") {
    const anim::Build b{anim::Sex::Male, 1.8f, 1.0f};
    const anim::Rig rig = anim::humanRig(b);
    const anim::Clip& walk = rig.clips[std::size_t(rig.clip("Walking"))];
    const float ankle = anim::humanJoints(b)[anim::bone::FootL].y;
    float lo = 1e9f, hi = -1e9f, handLo = 1e9f, handHi = -1e9f, footLo = 1e9f, footHi = -1e9f;
    for (float t = 0.0f; t < walk.duration; t += walk.duration / 40.0f) {
        const anim::Pose p = sampled(rig, "Walking", t);
        const glm::vec3 head = at(rig, p, anim::bone::Head), hips = at(rig, p, anim::bone::Hips);
        lo = std::min(lo, hips.y), hi = std::max(hi, hips.y);
        CHECK(std::abs(head.z - hips.z) < 0.12f);  // upright
        CHECK(std::abs(head.x) < 0.05f);
        const glm::vec3 hand = at(rig, p, anim::bone::HandR), foot = at(rig, p, anim::bone::FootL);
        handLo = std::min(handLo, hand.z), handHi = std::max(handHi, hand.z);
        footLo = std::min(footLo, foot.z), footHi = std::max(footHi, foot.z);
        CHECK(foot.y > ankle - 0.01f);  // never through the ground
    }
    CHECK(hi - lo < 0.06f);              // a gentle bob
    CHECK(hi - lo > 0.005f);
    CHECK(handHi - handLo < 0.35f);      // calm arms
    CHECK(footHi - footLo > 0.6f);       // a real stride
    // While planted (early in the left stance) the ankle is at the ground.
    const anim::Pose p = sampled(rig, "Walking", 0.2f * walk.duration);
    CHECK(at(rig, p, anim::bone::FootL).y == doctest::Approx(ankle).epsilon(0.02));

    // Running leans a little and bends the elbows; dying ends lying low.
    const anim::Pose run = sampled(rig, "Running", 0.1f);
    const glm::vec3 elbow = at(rig, run, anim::bone::LowerArmR), hand = at(rig, run, anim::bone::HandR);
    CHECK(elbow.y - hand.y < 0.2f);
    anim::Pose dead = anim::restPose(rig);
    anim::sample(rig.clips[std::size_t(rig.clip("Death"))], 5.0f, false, dead);
    for (int i = 0; i < anim::bone::Count; ++i) CHECK(at(rig, dead, i).y < 0.5f);
    // Aiming holds the right hand out ahead at shoulder height.
    const anim::Pose aim = sampled(rig, "Aim", 0.3f);
    const glm::vec3 shoulder = at(rig, aim, anim::bone::UpperArmR), aimHand = at(rig, aim, anim::bone::HandR);
    CHECK(aimHand.z < shoulder.z - 0.45f);
    CHECK(std::abs(aimHand.y - shoulder.y) < 0.12f);
}

#include "anim/human_mesh.hpp"

TEST_CASE("human mesh: every look is a valid skinned body of its height") {
    int dresses = 0, beards = 0, flannels = 0;
    for (std::uint64_t seed = 0; seed < 40; ++seed) {
        const anim::Look look = anim::randomLook(seed, seed % 2 ? anim::Sex::Female : anim::Sex::Male);
        dresses += look.top == anim::Top::Dress;
        beards += look.beard;
        flannels += look.top == anim::Top::Flannel;
        const std::vector<anim::SkinVertex> v = anim::humanMesh(look);
        CAPTURE(seed);
        REQUIRE(v.size() % 3 == 0);
        CHECK(v.size() / 3 > 2000);
        CHECK(v.size() / 3 < 9000);
        glm::vec3 lo(1e9f), hi(-1e9f);
        int skin = 0;
        for (const anim::SkinVertex& x : v) {
            lo = glm::min(lo, x.pos), hi = glm::max(hi, x.pos);
            CHECK(x.weights.x + x.weights.y + x.weights.z + x.weights.w == doctest::Approx(1.0f));
            for (int k = 0; k < 4; ++k) CHECK(int(x.joints[k]) < anim::bone::Count);
            CHECK(std::abs(glm::length(x.normal) - 1.0f) < 1e-3f);
            skin += x.material == Material::Skin;
        }
        CHECK(skin > 0);
        CHECK(lo.y == doctest::Approx(0.0f).epsilon(0.01));
        CHECK(hi.y > look.build.height - 0.03f);
        CHECK(hi.y < look.build.height + 0.07f);  // hair and hats on top
        CHECK(hi.x - lo.x < 0.7f);                // arms down, at the sides
        CHECK(hi.z - lo.z < 0.45f);
        // Triangles face along their vertex normals.
        for (std::size_t i = 0; i < v.size(); i += 3) {
            const glm::vec3 n = glm::cross(v[i + 1].pos - v[i].pos, v[i + 2].pos - v[i].pos);
            CHECK(glm::dot(n, v[i].normal + v[i + 1].normal + v[i + 2].normal) >= 0.0f);
        }
    }
    CHECK(dresses > 0);
    CHECK(beards > 0);
    CHECK(flannels > 0);
}
