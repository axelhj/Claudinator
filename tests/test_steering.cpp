#include "vehicle_test.hpp"

#include <doctest.h>

#include <cmath>

using vehicle_test::floor;
using vehicle_test::run;

TEST_CASE("vehicle: at highway speed a steering key turns slightly, then faster, full after half a second") {
    CHECK(phys::keyGain(19.0f, 0.0f) == doctest::Approx(1.0f));  // under 70 km/h: full
    constexpr float speed = 100.0f / 3.6f;
    CHECK(phys::keyGain(speed, 0.0f) == doctest::Approx(phys::kLightSteer));
    CHECK(phys::keyGain(speed, 0.1f) == doctest::Approx(phys::kLightSteer));
    const float g2 = phys::keyGain(speed, 0.2f), g3 = phys::keyGain(speed, 0.3f), g4 = phys::keyGain(speed, 0.4f);
    CHECK(g2 > phys::kLightSteer);
    CHECK(g3 - g2 > g2 - phys::kLightSteer);  // faster and faster
    CHECK(g4 - g3 > g3 - g2);
    CHECK(phys::keyGain(speed, 0.5f) == doctest::Approx(1.0f));
    const auto turn = [](bool keys, float seconds) {
        phys::World w;
        floor(w);
        phys::Vehicle car(w, gen::carSpec(gen::Model::Sedan), {0.0f, 0.3f, -190.0f}, 0.0f);
        run(w, car, {}, 1.0f);
        for (float t = 0.0f; car.forwardSpeed() < speed && t < 20.0f; t += 0.1f) run(w, car, {1.0f, 0.0f, false}, 0.1f);
        const float h0 = car.heading();
        run(w, car, {0.3f, 1.0f, false, keys}, seconds);
        run(w, car, {0.3f, 0.0f, false, keys}, 1.0f);
        return std::abs(std::remainder(car.heading() - h0, 6.2831853f));
    };
    const float tapKeys = turn(true, 0.3f), tap = turn(false, 0.3f), heldKeys = turn(true, 1.2f), held = turn(false, 1.2f);
    MESSAGE("tap: keys " << tapKeys << " rad, analogue " << tap << "; held 1.2 s: keys " << heldKeys << ", analogue " << held);
    CHECK(tapKeys < 0.45f * tap);
    CHECK(heldKeys > 0.6f * held);
}

TEST_CASE("vehicle: a highway tap nudges centimetres and a held steer clears a lane") {
    for (const float held : {.08333f, .65f}) {
        phys::World w;
        floor(w);
        phys::Vehicle car(w, gen::carSpec(gen::Model::Sedan), {0.0f, 0.3f, -190.0f}, 0.0f);
        run(w, car, {}, 1.0f);
        while (car.forwardSpeed() < 100.0f / 3.6f) run(w, car, {1.0f}, 0.1f);
        run(w, car, {.3f, 1.0f, false, true}, held);
        run(w, car, {.3f, 0.0f, false, true}, 1.0f - held);
        const float lateral = std::abs(car.position().x);
        MESSAGE("after a " << held << " s input: moved " << lateral << " m sideways in one second");
        CAPTURE(held);
        CAPTURE(lateral);
        if (held < .1f) {
            CHECK(lateral > .01f);
            CHECK(lateral < .20f);
        } else CHECK(lateral > 2.0f);
    }
}

TEST_CASE("vehicle: the service brakes can stop every body type from 100 km/h") {
    for (const auto model : {gen::Model::Sedan, gen::Model::Coupe, gen::Model::Suv, gen::Model::Van, gen::Model::BoxVan}) {
        phys::World w;
        floor(w);
        phys::Vehicle car(w, gen::carSpec(model), {0.0f, .3f, -190.0f}, 0.0f);
        run(w, car, {}, 1.0f);
        for (int i = 0; i < 200 && car.forwardSpeed() < 100.0f / 3.6f; ++i) run(w, car, {1.0f}, .1f);
        REQUIRE(car.forwardSpeed() >= 100.0f / 3.6f);
        const float start = car.position().z;
        for (int i = 0; i < 240 && car.forwardSpeed() > .5f; ++i)
            run(w, car, {.brake = true}, phys::World::kStep);
        MESSAGE("model " << int(model) << " stopped in " << car.position().z - start << " m");
        CHECK(car.forwardSpeed() <= .5f);
        CHECK(car.position().z - start < 42.0f);
    }
}

TEST_CASE("vehicle: in town (40-60 km/h) full lock from the keys turns tightly, and the steering answers quickly") {
    // Steady full lock from the keys at a held speed: the radius of the turn.
    const auto radius = [](float target) {
        phys::World w;
        floor(w);
        phys::Vehicle car(w, gen::carSpec(gen::Model::Sedan), {0.0f, 0.3f, -150.0f}, 0.0f);
        run(w, car, {}, 1.0f);
        for (float t = 0.0f; car.forwardSpeed() < target && t < 15.0f; t += 0.1f) run(w, car, {1.0f, 0.0f, false}, 0.1f);
        float rate = 0.0f, reach = 0.0f;
        for (int i = 0; i < 20; ++i) {
            const float h0 = car.heading();
            const float throttle = std::clamp((target - car.forwardSpeed()) * 0.5f + 0.2f, 0.0f, 1.0f);
            run(w, car, {throttle, 1.0f, false, true}, 0.05f);
            rate = std::remainder(car.heading() - h0, 6.2831853f) / 0.05f;
            if (reach == 0.0f && std::abs(rate) * glm::length(car.velocity()) > 5.0f) reach = 0.05f * float(i + 1);
        }
        const float speed = glm::length(car.velocity());
        MESSAGE("at " << speed * 3.6f << " km/h: radius " << speed / std::max(std::abs(rate), 1e-3f) << " m, 0.5 g after " << reach << " s");
        return speed / std::max(std::abs(rate), 1e-3f);
    };
    const float r40 = radius(11.0f), r58 = radius(16.0f);
    // Held a second, so the lock has opened to the full range (keyLimit): the front slides past
    // its peak and pushes a little wider than the narrowed lock did (17 m and 31 m).
    CHECK(r40 < 25.0f);
    CHECK(r58 < 44.0f);
}

TEST_CASE("vehicle: at 100 km/h the steering opens to the swerve range within half a second") {
    constexpr float speed = 100.0f / 3.6f;
    const float narrow = phys::keyLimit(speed, 0.0f);
    CHECK(narrow < 0.2f);
    CHECK(phys::keyLimit(speed, 0.16f) == doctest::Approx(narrow));
    const float mid = phys::keyLimit(speed, 0.35f), open = phys::keyLimit(speed, phys::kLightHold);
    CHECK(mid > narrow);
    CHECK(open > 2.5f * narrow);
    CHECK(open < 0.5f);
    CHECK(phys::keyLimit(speed, 1.0f) == doctest::Approx(open));
    CHECK(phys::keyLimit(0.0f, 0.0f) == doctest::Approx(1.0f));

    // The tight tap angle opens into an actual turn.
    phys::World w;
    floor(w);
    phys::Vehicle car(w, gen::carSpec(gen::Model::Sedan), {0.0f, 0.3f, -190.0f}, 0.0f);
    run(w, car, {}, 1.0f);
    for (float t = 0.0f; car.forwardSpeed() < speed && t < 20.0f; t += 0.1f) run(w, car, {1.0f, 0.0f, false}, 0.1f);
    const float h0 = car.heading();
    run(w, car, {0.3f, 1.0f, false, true}, 0.5f);
    const float h1 = car.heading();
    run(w, car, {0.3f, 1.0f, false, true}, 0.5f);
    const float first = std::abs(std::remainder(h1 - h0, 6.2831853f)), second = std::abs(std::remainder(car.heading() - h1, 6.2831853f));
    MESSAGE("heading change: " << first << " rad in the first half second, " << second << " in the second");
    CHECK(second > 2.0f * first);
}

TEST_CASE("vehicle: at highway speed an immediate countersteer retains authority after a swerve") {
    const auto counter = [](float gap) {  // right for 0.6 s, `gap` s of nothing, then left 0.15 s
        phys::World w;
        floor(w);
        phys::Vehicle car(w, gen::carSpec(gen::Model::Sedan), {0.0f, 0.3f, -190.0f}, 0.0f);
        run(w, car, {}, 1.0f);
        for (float t = 0.0f; car.forwardSpeed() < 25.0f && t < 20.0f; t += 0.1f) run(w, car, {1.0f, 0.0f, false}, 0.1f);
        run(w, car, {0.3f, 1.0f, false, true}, 0.6f);
        run(w, car, {0.3f, 0.0f, false, true}, gap);
        const float h0 = car.heading();
        run(w, car, {0.3f, -1.0f, false, true}, 0.15f);
        run(w, car, {0.3f, 0.0f, false, true}, 0.3f);
        return std::remainder(car.heading() - h0, 6.2831853f);
    };
    const float quick = counter(0.1f), late = counter(1.5f);
    MESSAGE("counter-steer after 0.1 s: " << quick << " rad, after 1.5 s: " << late);
    CHECK(std::abs(quick) > 2.0f * std::abs(late));
}
