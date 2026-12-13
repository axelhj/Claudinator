#include "bushes.hpp"

#include <doctest.h>

using namespace phys;

namespace {

                                                                           
Bushes oneBush() {
    Bushes b;
    gen::ColliderPost p;
    p.base = glm::vec3(10.0f, 0.0f, 10.0f);
    p.radius = 0.55f, p.height = 0.9f;
    b.add({0, 0}, {p});
    return b;
}

}              

TEST_CASE("bushes: a car pushes one aside and slows a little once; it springs back") {
    Bushes b = oneBush();
    CHECK(b.count() == 1);
                                                                                       
    traffic::Obstacle car{{9.5f, 0.0f}, {0.0f, 1.0f}, {0.0f, 15.0f}, 2.2f, 0.9f, 0.0f};
    float slowed = 0.0f;
    int hits = 0;
    float most = 0.0f;
    for (int i = 0; i < 90; ++i) {                         
        const std::vector<float> s = b.update({car}, 1.0f / 60.0f);
        slowed += s[0], hits += s[0] > 0.0f;
        std::vector<BushBend> bends;
        b.bends({10.0f, 0.0f, 10.0f}, 8, bends);
        if (!bends.empty()) {
            most = std::max(most, glm::length(bends[0].by));
            CHECK(bends[0].by.x > -0.05f);                                         
            CHECK(glm::length(bends[0].by) <= Bushes::kMaxBend * 0.9f + 1e-4f);
        }
        car.pos += car.vel / 60.0f;
    }
    CHECK(hits == 1);
    CHECK(slowed == doctest::Approx(15.0f * Bushes::kSlow));
    CHECK(most > 0.5f);
                                                                             
    std::vector<BushBend> bends;
    for (int i = 0; i < 600; ++i) b.update({car}, 1.0f / 60.0f);
    b.bends({10.0f, 0.0f, 10.0f}, 8, bends);
    CHECK(bends.empty());
}

TEST_CASE("bushes: a pusher elsewhere, or on another level, leaves it be; the player pushes it too") {
    Bushes b = oneBush();
    const traffic::Obstacle far{{30.0f, 30.0f}, {0.0f, 1.0f}, {0.0f, 10.0f}, 2.2f, 0.9f, 0.0f};
    const traffic::Obstacle above{{10.0f, 10.0f}, {0.0f, 1.0f}, {0.0f, 10.0f}, 2.2f, 0.9f, 6.0f};                 
    for (int i = 0; i < 30; ++i) CHECK(b.update({far, above}, 1.0f / 60.0f) == std::vector<float>{0.0f, 0.0f});
    std::vector<BushBend> bends;
    b.bends({10.0f, 0.0f, 10.0f}, 8, bends);
    CHECK(bends.empty());
                                                                                     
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
