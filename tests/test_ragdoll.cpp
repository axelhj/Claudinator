#include "ragdoll.hpp"

#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>

#include <doctest.h>

#include <glm/gtc/matrix_transform.hpp>

#include <cmath>

namespace {

void ground(phys::World& world) {
    JPH::BodyCreationSettings s(new JPH::BoxShape(JPH::Vec3(50.0f, 1.0f, 50.0f)), JPH::RVec3(0.0f, -1.0f, 0.0f),
                                JPH::Quat::sIdentity(), JPH::EMotionType::Static, phys::layers::kStatic);
    world.bodies().CreateAndAddBody(s, JPH::EActivation::DontActivate);
}

}              

TEST_CASE("ragdoll: falls in a heap, joints bend the right way, hands over a pose to stand up in") {
    using namespace anim::bone;
    phys::World world;
    ground(world);
    const anim::Build build{anim::Sex::Male, 1.8f, 1.0f};
    const anim::Rig rig = anim::humanRig(build);
    std::vector<glm::mat4> nodes = anim::globals(rig, anim::restPose(rig));
    for (glm::mat4& m : nodes) m = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.2f, 0.0f)) * m;
    phys::Ragdoll doll(world, rig, build, nodes, {0.0f, 0.5f, -3.0f}, 0);                    
    for (int i = 0; i < 300; ++i) world.step();
    CHECK(doll.resting());
    doll.nodes(nodes);
    CHECK(doll.hips().y < 0.35f);
    CHECK(doll.hips().z < -0.3f);
    for (std::size_t n = 0; n < nodes.size(); ++n) {
        CAPTURE(n);
        CHECK(nodes[n][3].y > -0.05f);                               
    }
    for (int thigh : {UpperLegL, UpperLegR}) {                             
        const glm::vec3 knee(nodes[std::size_t(thigh + 1)][3]), ankle(nodes[std::size_t(thigh + 2)][3]);
        const glm::vec3 local = glm::inverse(glm::mat3(nodes[std::size_t(thigh)])) * glm::normalize(ankle - knee);
        CHECK(local.z > -0.15f);
    }
    for (int upper : {UpperArmL, UpperArmR}) {                        
        const glm::vec3 elbow(nodes[std::size_t(upper + 1)][3]), wrist(nodes[std::size_t(upper + 2)][3]);
        const glm::vec3 local = glm::inverse(glm::mat3(nodes[std::size_t(upper)])) * glm::normalize(wrist - elbow);
        CHECK(local.z < 0.15f);
    }

    glm::vec3 feet;
    float yaw = 0.0f;
    const anim::Pose pose = doll.standFrame(0.0f, feet, yaw);
    const glm::mat4 frame = glm::translate(glm::mat4(1.0f), feet) * glm::rotate(glm::mat4(1.0f), -yaw, glm::vec3(0, 1, 0));
    const std::vector<glm::mat4> again = anim::globals(rig, pose);
    for (std::size_t n = 0; n < nodes.size(); ++n) CHECK(glm::length(glm::vec3((frame * again[n])[3]) - glm::vec3(nodes[n][3])) < 1e-3f);
                                                                                   
    CHECK_FALSE(doll.faceUp());
    CHECK(glm::vec3(again[Head][3]).z < glm::vec3(again[Hips][3]).z);
}

TEST_CASE("a long drop rotates the full body before impact") {
    phys::World world;
    ground(world);
    const anim::Build build{anim::Sex::Male, 1.8f, 1.f};
    const auto rig = anim::humanRig(build);
    auto nodes = anim::globals(rig, anim::restPose(rig));
    for (auto& m : nodes) m[3].y += 21.f;
    phys::Ragdoll doll(world, rig, build, nodes, {0,-7,-3}, 0);
    doll.tumble({-3.8f,.65f,0});
    for (int i = 0; i < 36; ++i) world.step();
    doll.nodes(nodes);
    CHECK(doll.hips().y > 10.f);
    CHECK(doll.fallSpeed() > 10.f);
    CHECK(nodes[anim::bone::Head][3].y < doll.hips().y);
}

TEST_CASE("a falling body keeps its joint spacing millions of metres from the origin") {
    phys::World world;
    const anim::Build build{anim::Sex::Male,1.8f,1.f};
    const auto rig=anim::humanRig(build);
    auto nodes=anim::globals(rig,anim::restPose(rig));
    const auto head=glm::vec3(nodes[anim::bone::Head][3]);
    const glm::dvec3 at(4100000.017,21.,-4000000.033);
    phys::Ragdoll doll(world,rig,build,nodes,{0,-9,0},0,at);
    doll.nodes(nodes,at);
    CHECK(glm::distance(head,glm::vec3(nodes[anim::bone::Head][3]))<.001f);
    doll.tumble({3.f,0.f,.65f});
    for (int i=0;i<50;++i) world.step();
    doll.nodes(nodes,doll.preciseHips());
    const auto delta=glm::vec3(nodes[anim::bone::Head][3]-nodes[anim::bone::Hips][3]);
    CHECK(glm::length(delta)>.38f);
    CHECK(glm::length(delta)<1.2f);
}
