#include "vehicle_shadows.hpp"
#include "daylight.hpp"
#include "weather.hpp"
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

TEST_CASE("the day clock: 12.5 min of day, 2.5 including night, faded at dusk and dawn, wrapping round") {
    using namespace dayclock;
    CHECK(kDay == 750.0);
    CHECK(kNight == 150.0);
    for (const double t : {0.0, 100.0, 400.0, 749.0, kCycle * 3 + 200.0}) {
        const Light l = at(t);
        CHECK(l.light == doctest::Approx(1.0f));
        CHECK(l.night == doctest::Approx(0.0f));
        CHECK(l.glow == doctest::Approx(0.0f));
    }
    for (const double t : {kDay + kFade + 1.0, 825.0, kCycle - kFade - 1.0, -60.0}) {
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
        for (int s=0;s<900;++s) {
            CHECK(dayclock::isNight(clock)==(s>=750));
            clock=dayclock::advance(clock,1.);
        }
        CHECK(clock==(cycle+1)*900.);
    }
    CHECK(dayclock::advance(749.0, 6.0) == doctest::Approx(755.0));
    CHECK(dayclock::advance(899.0, 6.0) == doctest::Approx(905.0));
    CHECK(dayclock::isNight(825.0));
    CHECK_FALSE(dayclock::isNight(dayclock::morning(825.0)));
    CHECK(dayclock::morning(825.0) == dayclock::kCycle);
}

TEST_CASE("celestial directions follow the clock, wraps and time skips") {
    using namespace dayclock;
    CHECK(kCycle==900.);
    CHECK(at(375.).sun.y>.8f);
    CHECK(at(825.).sun.y<-.8f);
    CHECK(at(825.).moon.y>.79f);
    CHECK(glm::dot(at(0.).sun,at(750.).sun)<-.79f);
    CHECK(glm::distance(at(0.).sun,at(900.).sun)<1.e-5f);
    CHECK(glm::distance(at(900.).moon,at(0.).moon)>.01f);
    for (int i=-1;i<903;++i) {
        const auto light=at(i);
        CHECK(glm::length(light.key)==doctest::Approx(1.f));
        CHECK(light.key.y>.1f);
        CHECK(glm::length(light.sun)==doctest::Approx(1.f));
        CHECK(glm::length(light.moon)==doctest::Approx(1.f));
        CHECK(glm::distance(light.sun,at(i+.1).sun)<.005f);
        CHECK(light.uniforms()[13]==light.key.y);
    }
    shadow::Sample a;
    a.time=0.;
    auto b=a;
    b.source=at(750.).key;
    CHECK(a.stale(1,b));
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

TEST_CASE("terrain receivers follow both cached shadow grids while changing LOD") {
    constexpr double start=20., duration=.85;
    std::array<shadow::Sample,shadow::kCascades> maps{};
    const glm::vec3 fine{915.f,886.f,909.f};
    // Signed packed offsets with a shared corner, interpolated on the face.
    const glm::vec3 heightDelta=glm::vec3(-281,0,122)/32.f;
    const glm::vec3 weights{.5f,.2f,.3f};
    const float base=glm::dot(fine,weights), displacement=glm::dot(heightDelta,weights);
    for (bool outgoing:{false,true}) for (int step=0;step<=8;++step) {
        const double now=start+duration*step/8.;
        maps[0].terrainTime=now-.021;
        maps[1].terrainTime=now-duration/8.; // capture interval is shorter than 125 ms
        glm::vec2 correction{};
        const auto blend=shadow::terrainMorph(now,start,duration,outgoing,maps,&correction);
        for (int i=0;i<shadow::kCascades;++i) {
            const auto prior=shadow::terrainMorph(maps[i].terrainTime,start,duration,outgoing,maps);
            const float caster=glm::dot(fine+prior*heightDelta,weights);
            const float receiver=base+blend*displacement+correction[i]*displacement;
            CHECK(std::abs(caster-receiver)<.0002f);
        }
        if (step==4) {
            CHECK(std::abs(correction.y*displacement)>.5f);
            CHECK(std::abs(correction.x)<std::abs(correction.y));
        }
    }
}

TEST_CASE("only cascades containing a retiring terrain grid expire with it") {
    shadow::Sample a{{0,0,0}, {0,2,0}, {0,0,-1}, {kAspect,kFov}, 5., 30.8};
    auto b=a, next=a;
    a.trackTerrain(31.1);
    a.trackTerrain(30.85);
    a.trackTerrain(31.2);
    next.time+=.01;
    next.terrainTime=30.84;
    CHECK_FALSE(a.stale(1,next));
    next.terrainTime=30.85;
    CHECK(a.stale(1,next));
    CHECK_FALSE(b.stale(1,next));
}

TEST_CASE("I switches to full night or morning without rewinding the clock") {
    using namespace dayclock;
    for (double start : {0., 60., kDay - .01, kCycle * 7. + 300.}) {
        const double dark = toggleDayNight(start);
        CHECK(dark > start);
        CHECK(isNight(dark));
        CHECK(at(dark).night == 1.f);
        const double day = toggleDayNight(dark);
        CHECK(day == morning(start));
        CHECK_FALSE(isNight(day));
        CHECK(at(day).night == 0.f);
    }
    CHECK(toggleDayNight(kDay) == kCycle);
    CHECK(toggleDayNight(kCycle - 1.) == kCycle);
}

TEST_CASE("P cycles automatic weather, rain, snow and three dry skies in every season") {
    using weather::Mode;
    using gen::TreeSeason;
    for (auto season : {TreeSeason::Summer, TreeSeason::Spring, TreeSeason::Autumn, TreeSeason::Winter}) {
        Mode mode = Mode::Auto;
        const auto initial = weather::forecast(season, mode, 42, 140.);
        mode = weather::nextMode(mode);
        CHECK(mode == Mode::Rain);
        CHECK(weather::forecast(season, mode, 42, 445.).y == 1.f);
        mode = weather::nextMode(mode);
        CHECK(mode == Mode::Snow);
        CHECK(weather::forecast(season, mode, 42, 60.).w == 1.f);
        mode = weather::nextMode(mode);
        CHECK(mode == Mode::Sunshine);
        CHECK(weather::forecast(season, mode, 42, 140.) == glm::vec4(season == TreeSeason::Winter ? 1.f : 0.f, 0.f, 0.f, 0.f));
        mode = weather::nextMode(mode);
        CHECK(mode == Mode::Scattered);
        CHECK(weather::forecast(season, mode, 42, 140.) == glm::vec4(initial.x,0.f,.06f,0.f));
        mode = weather::nextMode(mode);
        CHECK(mode == Mode::Overcast);
        CHECK(weather::forecast(season, mode, 42, 140.) == glm::vec4(initial.x,0.f,.94f,0.f));
        mode = weather::nextMode(mode);
        CHECK(mode == Mode::Auto);
        CHECK(weather::forecast(season, mode, 42, 140.) == initial);
    }
}

TEST_CASE("weather: fronts approach gradually in every season and leave winter snow on the ground") {
    using gen::TreeSeason;
    using weather::Mode;
    for (auto season : {TreeSeason::Summer, TreeSeason::Spring, TreeSeason::Autumn, TreeSeason::Winter}) {
        const auto dry = weather::forecast(season, Mode::Clear, 42, 60.);
        CHECK(dry.y == 0.f);
        CHECK(dry.w == 0.f);
        CHECK((dry.z > .4f) == (season == TreeSeason::Autumn || season == TreeSeason::Winter));
        const auto wet = weather::forecast(season, Mode::Rain, 42, 60.);
        CHECK(wet.y == 1.f);
        CHECK(wet.z > dry.z);
        CHECK(wet.w == 0.f);
        CHECK(wet.x == dry.x);
        float rain = 0, snow = 0, step = 0;
        auto prev = weather::forecast(season, Mode::Auto, 42, 0.);
        bool grounded = true, mixed = false;
        for (int i = 1; i < 6300; ++i) {
            const auto v = weather::forecast(season, Mode::Auto, 42, i * .1);
            grounded &= v.x == (season == TreeSeason::Winter ? 1.f : 0.f);
            mixed |= v.y * v.w > 0;
            rain = std::max(rain, v.y);
            snow = std::max(snow, v.w);
            const auto d = glm::abs(v-prev);
            step = std::max({step, d.y, d.z, d.w});
            prev = v;
        }
        CHECK(grounded);
        CHECK_FALSE(mixed);
        CHECK(rain > .5f);
        CHECK((snow > .5f) == (season == TreeSeason::Winter));
        CHECK(step < .02f);
    }
    CHECK(weather::forecast(TreeSeason::Summer, Mode::Auto, 42, 60.) == glm::vec4(0.f));
    CHECK(weather::forecast(TreeSeason::Winter, Mode::Auto, 42, 60.).w > .5f);
}

TEST_CASE("weather: manual switches ease and shelter excludes nearby precipitation") {
    using gen::TreeSeason;
    using weather::Mode;
    weather::Current state;
    auto light = dayclock::at(20.);
    const auto rain = weather::forecast(TreeSeason::Spring, Mode::Rain, 42, 20.);
    state.update(light, rain, .016f, 50.f, false, false);
    CHECK(light.weather == rain);
    CHECK(weather::audibility(light) == 1.f);
    state.update(light, rain, .016f, 50.f, false, true);
    CHECK(weather::audibility(light) < 1.f);
    CHECK(light.precipitationNear > 3.f);
    state.update(light, rain, .016f, 50.f, true, false);
    CHECK(weather::audibility(light) == 0.f);
    state.update(light, rain, .016f, 3200.f, false, false);
    CHECK(weather::audibility(light) == 0.f);
    const auto snow = weather::forecast(TreeSeason::Winter, Mode::Snow, 42, 20.);
    state.update(light, snow, .016f, 50.f, false, false);
    CHECK(light.weather.y > .9f);
    CHECK(light.weather.w < .1f);
    for (int i = 0; i < 300; ++i) state.update(light, snow, .016f, 50.f, false, false);
    CHECK(light.weather.y == 0.f);
    CHECK(light.weather.w == 1.f);
}

TEST_CASE("sunshine clears clouds without changing regional colour, winter cover or time of day") {
    using weather::Mode;
    for (double t : {100., 825.}) {
        weather::Current state;
        const auto frame = [&](Mode mode) {
            auto light = dayclock::at(t);
            const auto target = weather::forecast(gen::TreeSeason::Winter, mode, 42, t);
            state.update(light, target, .1f, 50.f, false, false, mode);
            return light;
        };
        CHECK(frame(Mode::Snow).sunshine == 0.f);
        const auto transition = frame(Mode::Sunshine);
        CHECK(transition.sunshine > 0.f);
        CHECK(transition.sunshine < 1.f);
        for (int i = 0; i < 50; ++i) frame(Mode::Sunshine);
        const auto sun = frame(Mode::Sunshine);
        CHECK(sun.sunshine == 1.f);
        CHECK(sun.clearSun == 0.f);
        CHECK(sun.night == dayclock::at(t).night);
        CHECK(sun.weather == glm::vec4(1, 0, 0, 0));
        for (int i = 0; i < 50; ++i) frame(Mode::Auto);
        CHECK(frame(Mode::Auto).sunshine == 0.f);
    }
}

TEST_CASE("vehicle shadows: taxi, rotation and lift-off invalidate even a sub-frame cache hit") {
    const glm::dvec3 origin{4000000.,0,-3100000.};
    const glm::vec3 eye(105,18,17);
    const auto fwd=glm::normalize(glm::vec3(0,-.17f,1));
    const auto maps=shadow::fitCascades(eye,fwd,kFov,kAspect);
    shadow::Sample sample{origin,eye,fwd,{kAspect,kFov},1.};
    shadow::VehicleCasters poses;
    AircraftDraw a;
    a.craft=gen::Craft::Widebody;
    a.origin=origin+glm::dvec3(105,0,96);
    a.joints.fill(glm::mat4(1));
    for (int tick=0;tick<61;++tick) {
        const double t=tick/120.;
        a.origin.z+=tick<30 ? .1 : .65;
        if (tick>=30) {
            a.origin.y+=.08;
            a.joints[0]=glm::rotate(glm::mat4(1),-.005f*(tick-30),glm::vec3(1,0,0));
        }
        poses.current.clear();
        const auto radius=poses.aircraft(a);
        CHECK(radius>gen::craftSpec(a.craft).wingHalf.x);
        auto next=sample;
        next.time=1.+t;
        CHECK_FALSE(sample.stale(1,next));
        REQUIRE(poses.moved(1,sample,maps[1]));
        poses.stamp(1,next,maps[1]);
        CHECK_FALSE(poses.moved(1,next,maps[1]));
        sample=next;
    }
    // A rotating prop alone, or aircraft far outside the map, must not
    // cost a full terrain pass. Gear, rotation and departure do matter.
    poses.current.clear();
    a.joints[1]=glm::rotate(glm::mat4(1),.7f,glm::vec3(0,0,1));
    poses.aircraft(a);
    auto remote=a;
    remote.origin.x+=10000.;
    poses.aircraft(remote);
    CHECK_FALSE(poses.moved(1,sample,maps[1]));
    poses.current[0].gear=glm::scale(glm::mat4(1),glm::vec3(.9f));
    CHECK(poses.moved(1,sample,maps[1]));
    poses.current[0].gear=a.joints[2];
    poses.current[0].body=glm::mat4(1);
    CHECK(poses.moved(1,sample,maps[1]));
    poses.current.clear();
    CHECK(poses.moved(1,sample,maps[1]));
}

TEST_CASE("vehicle shadows: cabin and trailer updates stay local to the near map") {
    const glm::vec3 eye(0,2,0), fwd(0,0,1);
    const auto maps=shadow::fitCascades(eye,fwd,kFov,kAspect);
    const shadow::Sample sample{{},eye,fwd,{kAspect,kFov},1.};
    shadow::VehicleCasters poses;
    VehicleDraw driver;
    driver.cockpit=true;
    poses.car(driver,glm::mat4(1),4.f);
    VehicleDraw trailer;
    trailer.model=gen::Model::FreightTrailer;
    trailer.origin={0,0,27};
    poses.car(trailer,glm::mat4(1),10.f);
    CHECK(poses.moved(0,sample,maps[0]));
    CHECK_FALSE(poses.moved(1,sample,maps[1]));
    poses.stamp(0,sample,maps[0]);
    REQUIRE(poses.stamped[0].size()==2);
    poses.current[1].centre.z+=.03;
    CHECK(poses.moved(0,sample,maps[0]));
}

TEST_CASE("desert weather fronts mostly stay dry and preserve explicit overrides") {
    using weather::Mode;
    constexpr auto summer=gen::TreeSeason::Summer;
    int storms=0;
    for (int i=0;i<200;++i) {
        const double t=210.*i+135.;
        storms+=weather::forecast(summer,Mode::Auto,42,t,true).y>0.f;
        for (auto mode:{Mode::Snow,Mode::Rain,Mode::Sunshine,Mode::Clear})
            CHECK(weather::forecast(summer,mode,42,t,true)==weather::forecast(summer,mode,42,t));
    }
    CHECK(storms>0);
    CHECK(storms<40);
}
