#include "daylight.hpp"
#include "shadow.hpp"

#include <doctest.h>

namespace {

constexpr float kFov = 1.0471976f;               
constexpr float kAspect = 16.0f / 9.0f;

bool insideMap(const glm::mat4& m, glm::vec3 p) {
    const glm::vec4 c = m * glm::vec4(p, 1.0f);
    return std::abs(c.x) <= 1.0f && std::abs(c.y) <= 1.0f && std::abs(c.z) <= 1.0f;
}

glm::vec3 lightPos(const glm::mat4& m, glm::vec3 p) { return glm::vec3(m * glm::vec4(p, 1.0f)); }

}              

TEST_CASE("cascade contains every corner of its frustum slice") {
    const glm::vec3 pos{12, 30, -7}, fwd = glm::normalize(glm::vec3(0.3f, -0.4f, -1.0f));
    for (int i = 0; i < shadow::kCascades; ++i) {
        const float n = shadow::kSplits[i], f = shadow::kSplits[i + 1];
        const shadow::Cascade c = shadow::fitCascade(pos, fwd, kFov, kAspect, n, f);
        for (const glm::vec3& p : shadow::sliceCorners(pos, fwd, kFov, kAspect, n, f))
            CHECK(insideMap(c.viewProj, p));
                                                                                         
        const glm::vec3 mid = pos + fwd * (0.5f * (n + f));
        CHECK(insideMap(c.viewProj, mid + shadow::kSunDir * (shadow::kCasterReach * 0.9f)));
    }
}

TEST_CASE("cascade size does not change when the camera turns") {
    const glm::vec3 pos{0, 2, 0};
    const shadow::Cascade a = shadow::fitCascade(pos, {0, 0, -1}, kFov, kAspect, 0.1f, 30.0f);
    const shadow::Cascade b = shadow::fitCascade(
        pos, glm::normalize(glm::vec3(0.7f, -0.2f, 0.4f)), kFov, kAspect, 0.1f, 30.0f);
    CHECK(a.radius == b.radius);
    CHECK(a.texelWorld == b.texelWorld);
    CHECK(a.texelWorld == doctest::Approx(2.0f * a.radius / shadow::kMapSize));
}

TEST_CASE("cascade moves in whole texels as the camera moves") {
    const glm::vec3 fwd{0, 0, -1};
    const shadow::Cascade a = shadow::fitCascade({0, 2, 0}, fwd, kFov, kAspect, 0.1f, 30.0f);
    const shadow::Cascade b = shadow::fitCascade({0.37f, 2, -1.21f}, fwd, kFov, kAspect, 0.1f, 30.0f);
                                                                                           
                              
    const glm::vec3 p{5, 0, -10};
    const glm::vec2 d = glm::vec2(lightPos(a.viewProj, p) - lightPos(b.viewProj, p)) *
                        (shadow::kMapSize * 0.5f);
    CHECK(std::abs(d.x - std::round(d.x)) < 1e-2f);
    CHECK(std::abs(d.y - std::round(d.y)) < 1e-2f);
}

TEST_CASE("the day clock: 7 min of day, 2 of night, faded at dusk and dawn, wrapping round") {
    using namespace dayclock;
    CHECK(kDay == 420.0);
    CHECK(kNight == 120.0);
    for (const double t : {0.0, 100.0, 400.0, 419.0, kCycle * 3 + 200.0}) {
        const Light l = at(t);
        CHECK(l.light == doctest::Approx(1.0f));
        CHECK(l.night == doctest::Approx(0.0f));
        CHECK(l.glow == doctest::Approx(0.0f));
    }
    for (const double t : {kDay + kFade + 1.0, 500.0, kCycle - kFade - 1.0, -60.0}) {                                
        const Light l = at(t);
        CHECK(l.light == doctest::Approx(kNightLight));
        CHECK(l.night == doctest::Approx(1.0f));
        CHECK(l.glow == doctest::Approx(1.0f));
    }
    float last = 1.0f;                                                              
    for (double t = kDay; t <= kDay + kFade; t += 1.0) {
        const Light l = at(t);
        CHECK(l.light <= last + 1e-6f);
        CHECK(l.glow >= l.night);
        last = l.light;
    }
    CHECK(at(kCycle - 0.01).light == doctest::Approx(1.0f).epsilon(0.01));                                 
}

TEST_CASE("the clock runs at real time through dusk and dawn") {
    double clock=0;
    for (int cycle=0;cycle<3;++cycle) {
        for (int s=0;s<540;++s) {
            CHECK(dayclock::isNight(clock)==(s>=420));
            clock=dayclock::advance(clock,1.);
        }
        CHECK(clock==(cycle+1)*540.);
    }
    CHECK(dayclock::advance(419.0, 6.0) == doctest::Approx(425.0));
    CHECK(dayclock::advance(539.0, 6.0) == doctest::Approx(545.0));
    CHECK(dayclock::isNight(480.0));
    CHECK_FALSE(dayclock::isNight(dayclock::morning(480.0)));
    CHECK(dayclock::morning(480.0) == dayclock::kCycle);
}

TEST_CASE("shadow cascades age independently and invalidate on motion or origin changes") {
    const shadow::Sample initial{{0,0,0}, {0,2,0}, {0,0,-1}, {kAspect,kFov}, 1.};
    auto next = initial;
    CHECK(shadow::Sample{}.stale(0, next));
    next.time += .02;
    CHECK_FALSE(initial.stale(0, next));
    next.time += .02;
    CHECK(initial.stale(0, next));
    CHECK_FALSE(initial.stale(1, next));
    next.time += .1;
    CHECK(initial.stale(1, next));
    next = initial;
    next.eye.x += 1.f;
    CHECK(initial.stale(0, next));
    CHECK_FALSE(initial.stale(1, next));
    next.forward = {1,0,0};
    CHECK(initial.stale(1, next));
    next = initial;
    next.origin.z += 256.;
    CHECK(initial.stale(1, next));
    next = initial;
    next.lens.y *= .7f;
    CHECK(initial.stale(1, next));
}
