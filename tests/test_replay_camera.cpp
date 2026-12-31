#include "replay_clearance.hpp"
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
}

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

TEST_CASE("replay frames every transport mode relative to its recorded body at planetary coordinates") {
    using namespace replay;
    const auto clear=[](auto,auto eye){return eye;};
    const glm::dvec3 centre(4372893.35,3300.,-1837245.75);
    for (auto mode:{Mode::Walk,Mode::Swim,Mode::Bike,Mode::Car,Mode::Boat,Mode::Train,Mode::Fall,
                   Mode::Canopy,Mode::Helicopter,Mode::Plane}) {
        CAPTURE(label(mode));
        Subject subject{centre,{.8f,0.f,.6f},mode,mode==Mode::Plane ? 22. : 5.};
        const auto frame=framing(subject);
        Follow rig;
        Camera camera;
        rig.place(camera,subject,{},0.f,clear);
        const auto eye=camera.precisePosition();
        const auto target=centre+glm::dvec3(0,frame.aim,0);
        CHECK(glm::dot(glm::normalize(target-eye),glm::dvec3(camera.forward()))>.99999);
        CHECK(eye.y==doctest::Approx(centre.y+frame.up));
        CHECK(glm::distance(horizontal(eye),horizontal(centre))==doctest::Approx(std::hypot(frame.side,frame.behind)));
        subject.at+=glm::dvec3(884.,-2500.,7.);
        rig.place(camera,subject,{},.01f,clear);
        CHECK(glm::distance(camera.precisePosition()-subject.at,eye-centre)<1.e-6);
        subject.at=centre;
        rig.place(camera,subject,{},.04f,clear);
        CHECK(camera.precisePosition()==eye);
        Controls controls;
        controls.up=1.f;
        controls.wheel=2.f;
        controls.mouse={42.f,-12.f};
        rig.place(camera,subject,controls,.1f,clear);
        CHECK(camera.precisePosition().y>eye.y);
        CHECK(camera.fovY<glm::radians(60.f));
        const auto aim=camera.forward();
        subject.forward=-subject.forward;
        rig.place(camera,subject,{},.08f,clear);
        CHECK(glm::distance(camera.forward(),aim)<1.e-5f);
    }
}

TEST_CASE("replay camera arms stop at rotated walls but can move away from them") {
    const gen::ColliderBox wall{{12.f,5.f,34.f},{5.f,2.f,.18f},{.6f,.8f}};
    const glm::dvec3 dir(.6,0.,.8),start=glm::dvec3(wall.centre)-dir*2.;
    CHECK(replay::beforeBox(wall,start,dir*4.,1.)==doctest::Approx(.41));
    CHECK(replay::beforeBox(wall,start,-dir*4.,1.)==1.);
    CHECK(replay::beforeBox(wall,start+glm::dvec3(0.,3.,0.),dir*4.,1.)==1.);
    CHECK(replay::beforeBox(wall,start,dir*4.,.23)==.23);
    CHECK(replay::beforeBox(wall,start,{},1.)==1.);
}

TEST_CASE("replay resets the camera arm after leaving a vehicle or entering a room") {
    const auto clear=[](auto,auto eye){return eye;};
    replay::Follow rig;
    replay::Controls travel;
    travel.mouse={130.f,-160.f};
    travel.forward=1.f;
    Camera camera;
    replay::Subject subject{{17.,7.,6.},{0.f,0.f,1.f},replay::Mode::Train};
    for (int i=0;i<60;++i) rig.place(camera,subject,travel,1.f/60,clear);
    subject.mode=replay::Mode::Walk;
    for (bool inside:{false,true}) {
        subject.inside=inside;
        rig.place(camera,subject,{},.01f,clear);
        const auto frame=replay::framing(subject);
        CHECK(camera.precisePosition().y==doctest::Approx(subject.at.y+frame.up));
        CHECK(camera.precisePosition().z==doctest::Approx(subject.at.z-frame.behind));
        CHECK(camera.precisePosition().x==doctest::Approx(subject.at.x-frame.side));
        rig.place(camera,subject,travel,.2f,clear);
    }
}

TEST_CASE("replay finds room to see the player in a lift and honours the manual camera") {
    replay::Follow rig;
    replay::Subject subject{{8091288.,15.,-2000090.},{0.f,0.f,-1.f},replay::Mode::Walk,1.,true};
    const auto centre=subject.at;
    const gen::ColliderBox wall{{0.f,1.f,.72f},{3.f,2.f,.12f},{0.f,1.f}};
    const auto clip=[&](auto focus,auto eye) {
        return focus+(eye-focus)*replay::beforeBox(wall,focus-centre,eye-focus,1.);
    };
    Camera camera;
    rig.place(camera,subject,{},.01f,clip);
    const auto first=camera.precisePosition();
    CHECK(first.z<centre.z+.421);
    CHECK(glm::distance(horizontal(centre),horizontal(first))>1.45);
    subject.at.z-=4.;
    rig.place(camera,subject,{},.06f,clip);
    CHECK(camera.precisePosition().z-subject.at.z==doctest::Approx(1.8));
    subject.at=centre;
    rig.place(camera,subject,{},0.f,clip);
    CHECK(camera.precisePosition()==first);
    replay::Controls control;
    control.mouse={45.f,15.f};
    rig.place(camera,subject,control,.05f,clip);
    const auto aim=camera.forward();
    subject.forward=-subject.forward;
    rig.place(camera,subject,{},.05f,clip);
    CHECK(glm::distance(camera.precisePosition(),first)<.00001);
    CHECK(glm::distance(camera.forward(),aim)<.00001f);
}
