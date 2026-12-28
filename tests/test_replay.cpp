#include "replay_tape.hpp"
#include "replay_camera.hpp"

#include <doctest.h>

namespace {

replay::Frame pose(double t) {
    replay::Frame f;
    f.time=t;
    f.water=t+50.;
    f.aircraft={230.*t,300.,-20.};
    f.planes.emplace_back();
    f.planes.back().origin=f.aircraft;
    f.planes.back().cockpit=true;
    return f;
}

}

TEST_CASE("replay retains the most recent 15 seconds at low and high frame rates") {
    for (int fps:{14,45,144}) {
        replay::Tape tape;
        for (int i=0;i<=fps*41;++i) {
            auto f=pose(112.+double(i)/fps);
            tape.sound({f.time,{},replay::Kind::Shot});
            tape.push(std::move(f));
        }
        CHECK(tape.size()<=363);
        CHECK(tape.first()==138.);
        CHECK(tape.last()==153.);
        CHECK(tape.sounds().front().time==138.);
        CHECK(tape.sample(152.971).aircraft().x==doctest::Approx(152.971*230.));
        CHECK(tape.sample(-100.).aircraft().x==doctest::Approx(138.*230.));
        CHECK(tape.sample(251.).water()==203.);
        CHECK(tape.bytes()<replay::Tape::budget);
    }
}

TEST_CASE("replay preserves a sub-frame strike and does not leak later wrecks or alter live visuals") {
    replay::Tape tape;
    const weapons::AirHit bomb{{11.,2.,-3.},weapons::AirWeapon::Bomb};
    const weapons::AirHit round{{91.,2.,-7.},weapons::AirWeapon::Cannon};
    tape.push(pose(9.));
    auto hit=pose(9.015);
    hit.planes[0].burnt=true;
    hit.particles.emplace_back();
    tape.push(std::move(hit),{&bomb,1});
    tape.push(pose(9.02),{&round,1});
    tape.push(pose(9.035));
    tape.push(pose(9.052));
    CHECK(tape.slowTimes()==std::vector<double>{9.015});
    REQUIRE(tape.focus(9.03));
    CHECK(tape.focus(9.03)->at==bomb.at);
    replay::Frame out;
    tape.sample(9.016).interpolate(out);
    CHECK(out.planes[0].burnt);
    CHECK_FALSE(out.planes[0].cockpit);
    CHECK(out.particles.size()==1);
    tape.sample(9.013).interpolate(out);
    CHECK(out.planes[0].origin.x==doctest::Approx(9.013*230.));
    CHECK_FALSE(out.planes[0].burnt);
    CHECK(out.particles.empty());
    CHECK(tape.sample(9.015).a.planes[0].cockpit);
    tape.push(pose(24.07));
    CHECK(tape.slowTimes().empty());
    CHECK_FALSE(tape.focus(24.));
}

TEST_CASE("replay anchors the camera to a distant strike without losing the pilot offset") {
    terrain::Island land(42);
    land.setGroundProfile([](std::uint64_t,glm::dvec2){return 21.;});
    const glm::dvec3 plane={100.,450.,300.}, hit={850.,21.,-480.};
    Camera c;
    replay::Director d;
    d.start(3.,18.,{13.});
    d.anchor(plane,hit);
    d.place(c,plane,{0,0,-1},hit,land);
    const auto eye=c.precisePosition();
    CHECK(glm::distance(glm::dvec2(eye.x,eye.z),glm::dvec2(hit.x,hit.z))==doctest::Approx(std::hypot(65.,38.)));
    CHECK(eye.y==doctest::Approx(81.));
    d.place(c,plane+glm::dvec3(73.,80.,-5.),{1,0,0},hit,land);
    CHECK(glm::distance(c.precisePosition(),eye+glm::dvec3(73.,0.,-5.))<1.e-5);
}

TEST_CASE("replay brings the final visible projectile to contact before showing damage") {
    replay::Tape tape;
    auto before=pose(10.);
    before.weapons.push_back({weapons::Id::Count,{0,10,0},glm::mat4(1),0,weapons::Visual::Bomb});
    before.feet.push_back({3,0,20});
    before.variants.push_back(1);
    tape.push(std::move(before));
    auto after=pose(10.05);
    after.particles.emplace_back();
    after.feet.push_back({3,0,22});
    after.variants.push_back(1);
    const weapons::AirHit hit{{1,0,0},weapons::AirWeapon::Bomb};
    tape.push(std::move(after),{&hit,1});
    replay::Frame out;
    tape.sample(10.04).interpolate(out);
    REQUIRE(out.weapons.size()==1);
    CHECK(out.weapons[0].at.y==doctest::Approx(2.));
    CHECK(out.feet[0].z==doctest::Approx(21.6));
    CHECK(out.particles.empty());
    tape.sample(10.05).interpolate(out);
    CHECK(out.weapons.empty());
    CHECK(out.particles.size()==1);
}
