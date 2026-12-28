#include "replay_camera.hpp"

#include <doctest.h>
#include <limits>

namespace {
glm::dvec2 horizontal(glm::dvec3 p) { return {p.x, p.z}; }

void seek(replay::Director& d, float seconds) {
    replay::Controls input;
    input.scrub = seconds;
    CHECK_FALSE(d.advance(.125f, input));
}
} // namespace

TEST_CASE("replay clock eases around impacts, even overlapping ones") {
    replay::Director d;
    d.start(20., 30., {25.125, 25., 25., 19.9, 40.});
    CHECK(d.time() == 20.);
    CHECK(d.speed() == 1.f);
    seek(d, 4.375f);
    CHECK(d.speed() == doctest::Approx(.625));
    seek(d, .625f);
    CHECK(d.speed() == .25f);
    CHECK_FALSE(d.advance(.5f, {}));
    CHECK(d.time() == doctest::Approx(25.125));
    CHECK(d.speed() == .25f);
    seek(d, .625f);
    CHECK(d.speed() == doctest::Approx(.625));
    seek(d, .5f);
    CHECK(d.speed() == 1.f);
    CHECK(d.advance(20.f, {}));
    CHECK(d.time() == 30.);
}

TEST_CASE("replay clock handles a long frame across the slowdown") {
    replay::Director a, b;
    a.start(0., 10., {2.});
    b.start(0., 10., {2.});
    CHECK_FALSE(a.advance(3.f, {}));
    for (int i = 0; i < 360; ++i) b.advance(1.f / 120.f, {});
    CHECK(a.time() < 2.25);
    CHECK(a.time() > 1.75);
    CHECK(std::abs(a.time() - b.time()) < .0001);
}

TEST_CASE("replay scrub can reach either endpoint and back while paused") {
    replay::Director d;
    d.start(11., 18., {});
    replay::Controls space;
    space.pause = true;
    CHECK_FALSE(d.advance(.25f, space));
    CHECK(d.paused());
    CHECK(d.speed() == 0.f);
    CHECK(d.time() == 11.);
    seek(d, 20.f);
    CHECK_FALSE(d.advance(5.f, {}));
    CHECK(d.time() == 18.);
    seek(d, -20.f);
    CHECK(d.time() == 11.);
    CHECK_FALSE(d.advance(.25f, space));
    CHECK_FALSE(d.paused());
    CHECK(d.time() == 11.25);
    seek(d, 10.f);
    CHECK(d.advance(.01f, {}));
}

TEST_CASE("replay arrows while paused permanently shift the aircraft chase in world XZ") {
    terrain::Island land(42);
    land.setGroundProfile([](std::uint64_t, glm::dvec2 p) { return 50. + .05 * p.x - .02 * p.y; });
    replay::Director d;
    d.start(0., 10., {3.});
    Camera c;
    const glm::dvec3 plane(120., 1400., 360.);
    const glm::dvec3 hit(120., 50., 360.);
    d.place(c, plane, {1, 0, 0}, hit, land);
    const auto start = c.precisePosition();
    const auto offset = horizontal(start - plane);
    CHECK(offset.x < -55.);
    CHECK(std::abs(offset.y) > 30.);
    CHECK(std::abs(glm::length(offset) - 75.) < 1.);
    CHECK(start.y == doctest::Approx(land.ground(horizontal(start)) + 60.));
    CHECK(glm::dot(glm::dvec3(c.forward()), glm::normalize(hit - start)) > .99999);

    replay::Controls arrows;
    arrows.pause = true;
    arrows.right = arrows.forward = 1.f;
    const auto direction = horizontal(glm::dvec3(c.right())) +
                           glm::normalize(horizontal(glm::dvec3(c.forward())));
    CHECK_FALSE(d.advance(.5f, arrows));
    d.place(c, plane, {1, 0, 0}, hit, land);
    const auto adjusted = c.precisePosition();
    CHECK(glm::distance(horizontal(adjusted - start), 125. * glm::normalize(direction)) < .001);
    CHECK(adjusted.y == doctest::Approx(land.ground(horizontal(adjusted)) + 60.));
    CHECK(d.time() == 0.);

    replay::Controls resume;
    resume.pause = true;
    CHECK_FALSE(d.advance(.2f, resume));
    const auto moved = plane + glm::dvec3(250., -700., 125.);
    d.place(c, moved, {0, -.5f, -1}, hit, land);
    const auto eye = c.precisePosition();
    CHECK(glm::distance(horizontal(eye - moved), horizontal(adjusted - plane)) < 1e-8);
    CHECK(eye.y == doctest::Approx(land.ground(horizontal(eye)) + 60.));
    CHECK(glm::dot(glm::dvec3(c.forward()), glm::normalize(hit - eye)) > .99999);
}

TEST_CASE("replay mouse aim and wheel zoom work while paused and reset on restart") {
    terrain::Island land(42);
    replay::Director d;
    d.start(0., 8., {});
    Camera c;
    const glm::dvec3 plane(10., 650., -5.);
    d.place(c, plane, {0, 0, -1}, std::nullopt, land);
    const float fov = c.fovY;
    const float yaw = c.yaw;
    CHECK(glm::dot(glm::dvec3(c.forward()), glm::normalize(plane - c.precisePosition())) > .99999);
    replay::Controls in;
    in.pause = true;
    in.wheel = 2.f;
    in.mouse = {100.f, -5000.f};
    d.advance(1.f, in);
    d.place(c, plane, {0, 0, -1}, std::nullopt, land);
    CHECK(c.fovY < fov);
    CHECK(c.yaw == doctest::Approx(yaw + 100.f * Camera::kMouseSensitivity));
    CHECK(c.pitch == Camera::kMaxPitch);
    const auto manual = c.forward();
    d.advance(.1f, {});
    d.place(c, plane, {0, 0, 1}, glm::dvec3(-800., 20., 780.), land);
    CHECK(glm::distance(c.forward(), manual) < .00001f);
    d.start(0., 8., {});
    d.place(c, plane, {0, 0, -1}, std::nullopt, land);
    CHECK(c.yaw == doctest::Approx(yaw));
    CHECK(c.fovY == fov);
    CHECK_FALSE(d.paused());
}

TEST_CASE("replay handles vertical flight, invalid input, coincident targets, water and roofs") {
    terrain::Island land(42);
    land.setGroundProfile([](std::uint64_t, glm::dvec2) { return -50.; });
    replay::Director d;
    d.start(0., 8., {std::numeric_limits<double>::quiet_NaN()}, true);
    const float bad = std::numeric_limits<float>::quiet_NaN();
    replay::Controls in;
    in.forward = in.right = in.wheel = bad;
    in.mouse = {bad, bad};
    CHECK_FALSE(d.advance(bad, in));
    CHECK(d.time() == 0.);
    Camera c;
    d.place(c, {0, 300, 0}, {0, -1, 0}, std::nullopt, land);
    const auto eye = c.precisePosition();
    CHECK(eye.y == 10.);
    d.place(c, {bad, 0, 0}, {bad, 0, bad}, eye, land);
    CHECK(std::isfinite(c.yaw));
    CHECK(std::isfinite(c.pitch));
    CHECK(std::isfinite(c.fovY));
    d.place(c, {0, 300, 0}, {0, 0, 0}, eye, land,
            [&](glm::dvec2 p, double ground) {
                CHECK(p == horizontal(eye));
                CHECK(ground == -50.);
                return 43.;
            });
    CHECK(c.precisePosition().y == 44.5);
    CHECK(std::isfinite(c.yaw));
    CHECK(std::abs(c.pitch) <= Camera::kMaxPitch);
}

TEST_CASE("replay vertical controls maintain a chosen ground clearance even when paused") {
    replay::Director d;
    d.start(0.,10.,{});
    CHECK(d.height()==60.);
    replay::Controls keys;
    keys.pause=true;
    keys.up=1.f;
    d.advance(.5f,keys);
    CHECK(d.height()==77.5);
    keys={};
    d.advance(.2f,keys);
    CHECK(d.height()==77.5);
    keys.up=-1.f;
    d.advance(.5f,keys);
    CHECK(d.height()==60.);
    d.advance(3.f,keys);
    CHECK(d.height()==2.);
    d.start(0.,10.,{},true);
    CHECK(d.height()==10.);
}

TEST_CASE("replay smooths mountain ridges without bobbing, clipping, or lag after a seek") {
    terrain::Island land(42);
    land.setGroundProfile([](std::uint64_t,glm::dvec2 p) {
        const double x=p.x;
        return 800.+.15*x+5.*std::sin(.35*x)+std::max(0.,130.-.82*std::abs(x));
    });
    for (bool heli:{false,true}) {
        replay::Director d;
        d.start(0.,15.,{},heli);
        Camera c;
        const auto place=[&](double x) {
            d.place(c,{x+65.,1400.,-38.},{1,0,0},std::nullopt,land);
            return c.precisePosition();
        };
        double raw=0,filtered=0,previous=0,last=0,above=0;
        for (int x=-250;x<=250;++x) {
            const auto eye=place(x);
            const auto h=land.ground(horizontal(eye));
            CHECK(eye.y>=h+(heli ? 4. : 24.)-1.e-6);
            if (x==0) above=eye.y;
            if (x>-250) {
                raw+=std::abs(h-previous);
                filtered+=std::abs(eye.y-last);
            }
            previous=h;
            last=eye.y;
        }
        MESSAGE("Replay vertical travel ",raw," m to ",filtered," m, heli ",heli);
        CHECK(filtered<.65*raw);
        seek(d,10.f);
        CHECK(place(0.).y==doctest::Approx(above));
        CHECK(place(0.).y==doctest::Approx(above));
    }
}
