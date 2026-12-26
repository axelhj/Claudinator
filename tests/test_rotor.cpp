#include "aircraft.hpp"
#include "gen/aircraft.hpp"
#include "gen/airfield.hpp"
#include "mesh_checks.hpp"
#include "planes.hpp"
#include "shared_plan.hpp"

#include <doctest.h>

#include <cmath>
#include <cstdio>
namespace {

bool run(phys::World& w, phys::Aircraft& a, const phys::FlightInput& in, float seconds) {
    for (int i = 0; i < int(seconds * 60.0f); ++i) {
        if (i % 4 == 0) a.fly(in, 4.0f * phys::World::kStep);
        w.step();
        a.afterStep();
        if (a.crashed()) return false;
    }
    return true;
}

}

TEST_CASE("helicopter cyclic stays usable through loops and barrel rolls") {
    const auto& land = plan42().island();
    for (bool roll : {false, true}) {
        phys::World world;
        phys::Aircraft heli(world, gen::Craft::Heli, land, {0, 1000, 0}, 0.0f);
        REQUIRE(run(world, heli, {.piloted = true}, 6.0f));
        const phys::FlightInput input{.pitch = float(!roll), .roll = float(roll), .piloted = true};
        const float initialAltitude = heli.position().y;
        bool poweredBank = false, poweredInversion = false, recovered = false;
        float lowest = 1.0f;
        for (int i = 0; i < 65 && !recovered; ++i) {
            const auto prior = heli.velocity();
            REQUIRE(run(world, heli, input, .1f));
            const auto velocityChange = heli.velocity() - prior;
            const float up = heli.body(1.0f)[1].y;
            lowest = std::min(lowest, up);
            recovered = lowest < -.95f && up > .95f;
            if (roll && i == 1) CHECK((up > .97f && heli.velocity().x < -.08f));
            poweredBank |= std::abs(up) < .15f && velocityChange.y < -.65f
                && std::abs(roll ? velocityChange.x : velocityChange.z) > 1.6f;
            poweredInversion |= up < -.97f && velocityChange.y < -2.3f;
        }
        CHECK(recovered);
        CHECK(poweredBank);
        CHECK(poweredInversion);
        CHECK(heli.position().y < initialAltitude - 15.0f);
        REQUIRE(run(world, heli, {.throttle = 1.0f, .piloted = true}, 3.0f));
        CHECK(heli.velocity().y > 5.0f);
    }
}
TEST_CASE("sideways flight needs counter-roll and added collective") {
    for (float side : {-1.0f, 1.0f}) {
        phys::World world;
        phys::Aircraft h(world, gen::Craft::Heli, plan42().island(), {0, 1000, 0}, 0.0f);
        REQUIRE(run(world, h, {.piloted = true}, 6.0f));
        REQUIRE(run(world, h, {.roll = side, .piloted = true}, .4f));
        REQUIRE(run(world, h, {.piloted = true}, .65f));
        const float bank = side * h.body(1.0f)[0].y, y = h.position().y;
        REQUIRE(run(world, h, {.piloted = true}, 2.0f));
        CHECK(side * h.body(1.0f)[0].y > bank + .03f);
        CHECK(h.position().y < y - 1.0f);
        CHECK(side * h.velocity().x < -5.0f);
        REQUIRE(run(world, h, {.throttle = .65f, .roll = -side, .piloted = true}, .45f));
        CHECK(h.velocity().y > 0);
        CHECK(std::abs(h.body(1.0f)[0].y) < bank);
    }
}
