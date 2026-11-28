#include "bushes.hpp"

#include <doctest.h>

using namespace phys;

namespace {

// One cell with one bush (radius 0.55 m, 0.9 m tall) at world (10, 0, 10).
Bushes oneBush() {
    Bushes b;
    gen::ColliderPost p;
    p.base = glm::vec3(10.0f, 0.0f, 10.0f);
    p.radius = 0.55f, p.height = 0.9f;
    b.add({0, 0}, {p});
    return b;
}

}  // namespace

TEST_CASE("bushes: a car pushes one aside and slows a little once; it springs back") {
    Bushes b = oneBush();
    CHECK(b.count() == 1);
    // A car (4.4 x 1.8 m) driving +z at 15 m/s, passing 0.5 m to the bush's left (-x).
    traffic::Obstacle car{{9.5f, 0.0f}, {0.0f, 1.0f}, {0.0f, 15.0f}, 2.2f, 0.9f, 0.0f};
    float slowed = 0.0f;
    int hits = 0;
    float most = 0.0f;
    for (int i = 0; i < 90; ++i) {  // 1.5 s at 60 Hz: 22 m
        const std::vector<float> s = b.update({car}, 1.0f / 60.0f);
        slowed += s[0], hits += s[0] > 0.0f;
        std::vector<BushBend> bends;
        b.bends({10.0f, 0.0f, 10.0f}, 8, bends);
        if (!bends.empty()) {
            most = std::max(most, glm::length(bends[0].by));
            CHECK(bends[0].by.x > -0.05f);  // pushed away from the car's side (+x)
            CHECK(glm::length(bends[0].by) <= Bushes::kMaxBend * 0.9f + 1e-4f);
        }
        car.pos += car.vel / 60.0f;
    }
    CHECK(hits == 1);
    CHECK(slowed == doctest::Approx(15.0f * Bushes::kSlow));
    CHECK(most > 0.5f);
    // Free again: it springs back, overshooting a little, and comes to rest.
    std::vector<BushBend> bends;
    for (int i = 0; i < 600; ++i) b.update({car}, 1.0f / 60.0f);
    b.bends({10.0f, 0.0f, 10.0f}, 8, bends);
    CHECK(bends.empty());
}

TEST_CASE("bushes: a pusher elsewhere, or on another level, leaves it be; the player pushes it too") {
    Bushes b = oneBush();
    const traffic::Obstacle far{{30.0f, 30.0f}, {0.0f, 1.0f}, {0.0f, 10.0f}, 2.2f, 0.9f, 0.0f};
    const traffic::Obstacle above{{10.0f, 10.0f}, {0.0f, 1.0f}, {0.0f, 10.0f}, 2.2f, 0.9f, 6.0f};  // on a viaduct
    for (int i = 0; i < 30; ++i) CHECK(b.update({far, above}, 1.0f / 60.0f) == std::vector<float>{0.0f, 0.0f});
    std::vector<BushBend> bends;
    b.bends({10.0f, 0.0f, 10.0f}, 8, bends);
    CHECK(bends.empty());
    // The player (a 0.3 m box) walking into it at 1.5 m/s: pushed, but never slowed.
    traffic::Obstacle walker{{10.0f, 8.5f}, {0.0f, 1.0f}, {0.0f, 1.5f}, 0.3f, 0.3f, 0.0f};
    for (int i = 0; i < 60; ++i) {
        CHECK(b.update({walker}, 1.0f / 60.0f)[0] == 0.0f);
        walker.pos += walker.vel / 60.0f;
    }
    b.bends({10.0f, 0.0f, 10.0f}, 8, bends);
    REQUIRE(bends.size() == 1);
    CHECK(bends[0].base.x == doctest::Approx(10.0));
    b.remove({0, 0});
    CHECK(b.count() == 0);
}
