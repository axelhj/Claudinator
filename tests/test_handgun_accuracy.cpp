#include "weapons.hpp"
#include "physics.hpp"
#include "rng.hpp"
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <doctest.h>

TEST_CASE("aimed handguns reliably hit person-sized targets at useful distances") {
    for (const auto weapon : {weapons::Id::Pistol, weapons::Id::HeavyPistol})
        for (const float distance : {25.0f, 50.0f, 75.0f}) {
            phys::World world;
            JPH::BodyCreationSettings body(new JPH::BoxShape({.25f, .65f, .2f}), {0, 1.3f, -distance},
                                           JPH::Quat::sIdentity(), JPH::EMotionType::Static,
                                           phys::layers::kStatic);
            const auto target = world.bodies().CreateAndAddBody(body, JPH::EActivation::DontActivate);
            const auto &spec = weapons::spec(weapon);
            int hits = 0, previous = 0;
            for (int i = 0; i < 512; ++i) {
                Rng random(rng::hash(42, i, int(weapon))), oldRandom(rng::hash(42, i, int(weapon)));
                JPH::BodyID hit;
                glm::vec3 point;
                const auto ray = weapons::spreadRay({0, 0, -1}, spec.spread, random);
                hits += world.castRay({0, 1.3f, 0}, ray, spec.range, hit, point) && hit == target;
                const auto old =
                    weapons::spreadRay({0, 0, -1}, weapon == weapons::Id::Pistol ? .01f : .02f, oldRandom);
                previous += world.castRay({0, 1.3f, 0}, old, spec.range, hit, point) && hit == target;
            }
            MESSAGE(std::string(spec.name), " at ", distance, "m: ", previous, " -> ", hits, " /512 hits");
            CHECK(hits >= 486);
            if (distance >= 50) CHECK(hits > previous + 128);
            JPH::BodyID hit;
            glm::vec3 point;
            CHECK_FALSE(world.castRay({0, 1.3f, distance + spec.range}, {0, 0, -1}, spec.range, hit, point));
        }
}
TEST_CASE("handgun rays preserve muzzle-side wall obstruction") {
    phys::World world;
    JPH::BodyCreationSettings wall(new JPH::BoxShape({2, 2, .1f}), {0, 1, -1}, JPH::Quat::sIdentity(),
                                   JPH::EMotionType::Static, phys::layers::kStatic);
    const auto obstruction = world.bodies().CreateAndAddBody(wall, JPH::EActivation::DontActivate);
    Rng random(42);
    JPH::BodyID hit;
    glm::vec3 point;
    const auto ray = weapons::spreadRay({0, 0, -1}, weapons::spec(weapons::Id::Pistol).spread, random);
    REQUIRE(world.castRay({0, 1.4f, 0}, ray, weapons::spec(weapons::Id::Pistol).range, hit, point));
    CHECK(hit == obstruction);
    CHECK(glm::length(point - glm::vec3(0, 1.4f, 0)) < 1.1f);
}
