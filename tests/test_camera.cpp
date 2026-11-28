#include "camera.hpp"

#include <doctest.h>

namespace {
bool near(glm::vec3 a, glm::vec3 b) { return glm::length(a - b) < 1e-4f; }
}  // namespace

TEST_CASE("camera at yaw 0 looks along -Z with +X to the right") {
    Camera c;
    CHECK(near(c.forward(), {0, 0, -1}));
    CHECK(near(c.right(), {1, 0, 0}));
}

TEST_CASE("lookAt points forward at the target") {
    Camera c;
    c.pos = {-22, 14, 28};
    const glm::vec3 target{3, 4, -5};
    c.lookAt(target);
    CHECK(near(c.forward(), glm::normalize(target - c.pos)));
}

TEST_CASE("walk mode stays at eye height and ignores pitch") {
    Camera c;
    c.walk = true;
    c.pitch = -1.0f;  // looking down
    CameraInput in;
    in.move.z = 1.0f;
    c.update(in, 1.0f);
    CHECK(c.pos.y == doctest::Approx(Camera::kEyeHeight));
    CHECK(c.pos.z == doctest::Approx(-Camera::kWalkSpeed));
}

TEST_CASE("wheel speed scaling compounds and is clamped") {
    Camera c;
    c.scaleSpeed(2.0f);
    CHECK(c.speedScale == doctest::Approx(1.5625f));
    c.scaleSpeed(-100.0f);
    CHECK(c.speedScale == doctest::Approx(0.05f));
    c.scaleSpeed(1000.0f);
    CHECK(c.speedScale == doctest::Approx(50.0f));
}

TEST_CASE("diagonal movement is not faster") {
    Camera c;
    CameraInput in;
    in.move = {1, 0, 1};
    const glm::vec3 start = c.pos;
    c.update(in, 1.0f);
    CHECK(glm::length(c.pos - start) == doctest::Approx(Camera::kFlySpeed));
}

#include "window_size.hpp"

TEST_CASE("window size: 1920x1080 to play, shrunk to fit a small display; shots 1280x720") {
    CHECK(windowSize({2560, 1400}, false) == glm::ivec2(1920, 1080));
    CHECK(windowSize({2560, 1400}, true) == glm::ivec2(1280, 720));
    CHECK(windowSize({0, 0}, false) == glm::ivec2(1920, 1080));
    const glm::ivec2 small = windowSize({1920, 1040}, false);  // a 1080p screen less its task bar
    CHECK(small.y <= 1040 - 48);
    CHECK(small.x <= 1920);
    CHECK(float(small.x) / float(small.y) == doctest::Approx(16.0f / 9.0f).epsilon(0.01));
}
