#include "replay_tape.hpp"
#include "replay_camera.hpp"

#include <doctest.h>

namespace {

replay::Frame pose(double t) {
    replay::Frame f;
    f.time=t;
    f.water=t+50.;
    f.subject.at={230.*t,300.,-20.};
    f.planes.emplace_back();
    f.planes.back().origin=f.subject.at;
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
        CHECK(tape.sample(152.971).subject().at.x==doctest::Approx(152.971*230.));
        CHECK(tape.sample(-100.).subject().at.x==doctest::Approx(138.*230.));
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

TEST_CASE("replay keeps the old subject until boarding, then shows an external driver") {
    replay::Tape tape;
    auto first=pose(7.);
    first.subject={{7956201.,1.,-5.},{0,0,-1},replay::Mode::Walk};
    first.wake.push_back({{2.,9.},{0.,-1.},17.f,-.62f});
    first.bends.bushes.emplace_back();
    first.cars.emplace_back().cockpit=true;
    first.boats.emplace_back().cockpit=true;
    first.trains.emplace_back().cockpit=true;
    tape.push(std::move(first));
    auto next=pose(7.05);
    next.subject={{7956204.,2.,-8.},{1,0,0},replay::Mode::Car,4.2};
    tape.push(std::move(next));
    replay::Frame shown;
    tape.sample(7.049).interpolate(shown);
    CHECK(shown.subject.mode==replay::Mode::Walk);
    CHECK(shown.subject.at.x==7956201.);
    REQUIRE(shown.wake.size()==1);
    CHECK(shown.wake[0].seconds==17.f);
    CHECK(shown.bends.bushes.size()==1);
    CHECK_FALSE(shown.boats.front().cockpit);
    CHECK_FALSE(shown.cars.front().cockpit);
    CHECK_FALSE(shown.trains.front().cockpit);
    CHECK(tape.sample(7.).a.boats.front().cockpit);
    CHECK(tape.sample(7.).a.cars.front().cockpit);
    CHECK(tape.sample(7.).a.trains.front().cockpit);
    tape.sample(7.05).interpolate(shown);
    CHECK(shown.subject.mode==replay::Mode::Car);
    CHECK(shown.subject.at.x==7956204.);
    CHECK(shown.subject.size==4.2);
    CHECK(shown.wake.empty());
}

TEST_CASE("replay preserves the earlier room and glass even after leaving the building") {
    replay::Room room;
    gen::InteriorPlan plan{};
    plan.seed=12;
    plan.origin={-5401.,20.,32222.4};
    plan.floors.resize(3);
    room.capture(&plan,0,.37f);
    const auto first=room;
    room.capture(&plan,1,1.f);
    CHECK(room.plan==first.plan);
    CHECK(first.floor==0);
    CHECK(room.floor==1);
    CHECK(first.visibility==.37f);
    plan.broken.emplace_back();
    room.capture(&plan,1,1.f);
    REQUIRE(room.plan!=first.plan);
    CHECK(first.plan->broken.empty());
    CHECK(room.plan->broken.size()==1);
    room.capture(nullptr,-1,0.f);
    CHECK_FALSE(room.plan);
    CHECK(first.plan->floors.size()==3);
}

TEST_CASE("replay follows the short arc across north and cuts over a teleport") {
    replay::Subject s{{3921.,6.,584.},{-.01,0,1},replay::Mode::Bike};
    auto next=s;
    next.forward.x=.01f;
    next.at.x+=4.;
    const auto mid=s.interpolate(next,.5,.1);
    CHECK(mid.at.x==3923.);
    CHECK(std::abs(mid.forward.x)<.001f);
    CHECK(mid.forward.z>.999f);
    next.at.x+=600.;
    CHECK(s.interpolate(next,.8,.1).at==s.at);
}

TEST_CASE("replay preserves sub-tick vehicle changes and resumes regular sampling") {
    replay::Tape tape;
    tape.push(pose(9.));
    tape.push(pose(9.012));
    auto mounted=pose(9.015);
    mounted.subject.mode=replay::Mode::Bike;
    tape.push(std::move(mounted));
    tape.push(pose(9.021));
    tape.push(pose(9.029));
    tape.push(pose(9.048));
    CHECK(tape.sample(9.014).subject().mode==replay::Mode::Walk);
    CHECK(tape.sample(9.014).a.time==9.012);
    CHECK(tape.sample(9.015).subject().mode==replay::Mode::Bike);
    CHECK(tape.sample(9.020).subject().mode==replay::Mode::Bike);
    CHECK(tape.sample(9.021).subject().mode==replay::Mode::Walk);
    CHECK(tape.size()==5);
}

TEST_CASE("replay interpolates wheel, body and character rotations without shrinkage or changing flat tyres") {
    replay::Frame a,b,out;
    a.time=1.;
    b.time=1.125;
    const auto turn=glm::rotate(glm::mat4(1),glm::half_pi<float>(),glm::vec3(0,1,0));
    for (auto* f:{&a,&b}) {
        auto& car=f->cars.emplace_back();
        car.joints.fill(f==&a ? glm::mat4(1) : turn);
        car.doors[0]=f==&a ? 0.f : 1.f;
        f->feet.emplace_back(3.,4.,5.);
        f->variants.push_back(1);
        f->joints={car.joints[0]};
    }
    setFlat(a.cars[0].joints[1],.2f,.25f);
    setFlat(b.cars[0].joints[1],.1f,.35f);
    replay::Sample{a,b,.5,1.0625}.interpolate(out);
    CHECK(out.cars[0].doors[0]==.5f);
    CHECK(out.cars[0].joints[1][0].w==.2f);
    CHECK(out.cars[0].joints[1][1].w==.25f);
    CHECK(out.cars[0].joints[0][0].x==doctest::Approx(std::sqrt(.5)));
    CHECK(out.cars[0].joints[0]==out.joints[0]);
    CHECK(glm::determinant(glm::mat3(out.joints[0]))==doctest::Approx(1.));
    b.variants[0]=15;
    b.cars[0].origin={5000.,0.,0.};
    replay::Sample{a,b,.5,1.0625}.interpolate(out);
    CHECK(out.cars[0].joints[0]==a.cars[0].joints[0]);
    CHECK(out.joints==a.joints);
}

TEST_CASE("replay follows a flare between snapshots without jumping to another signal") {
    auto a=pose(37.),b=pose(37.05);
    const glm::dvec3 p(2824567.09,12.,-4750006.25);
    fx::Particles before,after;
    before.signal(p,1.f,.9f);
    before.signal(p+glm::dvec3(.5,0.,0.),4.f,.6f);
    after.signal(p+glm::dvec3(.5,1.4,0.),4.05f,.7f);
    after.trail(p,{3,0,1},.14f);
    after.signal(p+glm::dvec3(0.,2.8,0.),1.05f,.8f);
    a.particles=before.all();
    b.particles=after.all();
    replay::Frame out;
    replay::Sample{a,b,.5,37.025}.interpolate(out);
    REQUIRE(out.particles.size()==2);
    CHECK(out.particles[0].pos.x==p.x);
    CHECK(out.particles[0].pos.y==doctest::Approx(p.y+1.4));
    CHECK(out.particles[0].shade==doctest::Approx(.85));
    CHECK(out.particles[1].pos.y==doctest::Approx(p.y+.7));
    CHECK(out.particles[1].phase==doctest::Approx(4.025));
    CHECK(out.particles[1].age==0.f);
    CHECK(a.particles.front().pos==p);
    b.particles.back().pos.x+=50.;
    replay::Sample{a,b,.5,37.025}.interpolate(out);
    CHECK(out.particles.front().pos==p);

    // Impacts can give separate afterglows the same time of expiry.
    for (auto& f:a.particles) f.phase=24.f;
    for (auto& f:b.particles) f.phase=24.05f;
    b.particles.front().pos=a.particles.back().pos;
    b.particles.back().pos=p;
    replay::Sample{a,b,.5,37.025}.interpolate(out);
    CHECK(out.particles.front().pos==p);
    CHECK(out.particles.back().pos==a.particles.back().pos);
}

TEST_CASE("replay cuts cleanly across a lift, including the body and residents, and follows stairs smoothly") {
    const auto landing=[](double t,int floor,double y) {
        auto f=pose(t);
        f.room.floor=floor;
        f.subject.inside=true;
        f.subject.at={-6133227.5,y,3401995.3};
        f.playerShown=true;
        f.variants={0,6};
        f.feet={f.subject.at,f.subject.at+glm::dvec3(3.,0.,1.)};
        return f;
    };
    replay::Tape tape;
    tape.push(landing(11.,0,107.8));
    tape.push(landing(11.007,0,107.8));
    tape.push(landing(11.023,1,111.1));
    tape.push(landing(11.032,1,111.1));
    tape.push(landing(11.071,1,111.1));
    auto before=tape.sample(11.022);
    CHECK(before.a.time==11.007);
    CHECK(before.b.time==11.023);
    CHECK(before.subject().at.y==107.8);
    replay::Frame shown;
    before.interpolate(shown);
    CHECK(shown.room.floor==0);
    REQUIRE(shown.feet.size()==2);
    CHECK(shown.feet[0].y==107.8);
    CHECK(shown.feet[1].y==107.8);
    tape.sample(11.023).interpolate(shown);
    CHECK(shown.room.floor==1);
    CHECK(shown.feet[0].y==111.1);
    CHECK(shown.feet[1].y==111.1);
    const auto low=landing(17.,1,114.3),high=landing(17.06,2,114.5);
    replay::Sample{low,high,.5,17.03}.interpolate(shown);
    CHECK(shown.subject.at.y==doctest::Approx(114.4));
    CHECK(shown.feet[0].y==doctest::Approx(114.4));
}

TEST_CASE("replay uses the full aircraft at a bailout cut and waits for endpoint warmup") {
    auto flight=pose(7.),fall=pose(7.05);
    flight.subject.mode=replay::Mode::Plane;
    fall.subject.mode=replay::Mode::Fall;
    replay::Frame shown;
    replay::Sample{flight,fall,.9,7.045}.interpolate(shown);
    REQUIRE(shown.planes.size()==1);
    CHECK_FALSE(shown.planes.front().cockpit);
    CHECK(flight.planes.front().cockpit);

    replay::Director d;
    d.start(7.,7.05,{});
    CHECK_FALSE(d.advance(0.f,{.scrub=1.f}));
    CHECK_FALSE(d.advance(0.f,{}));
    CHECK(d.time()==7.05);
    CHECK(d.advance(.01f,{}));
}
