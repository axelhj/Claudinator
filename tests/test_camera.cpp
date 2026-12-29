#include "camera.hpp"
#include "gen/car.hpp"
#include "gen/motorcycle_pose.hpp"
#include "gen/aircraft.hpp"
#include "road_demo.hpp"
#include "shared_plan.hpp"

#include <doctest.h>

namespace {
bool near(glm::vec3 a, glm::vec3 b) { return glm::length(a - b) < 1e-4f; }
}              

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

TEST_CASE("the camera view stays finite even when the aircraft points straight up or down") {
    Camera camera;
    camera.place({236.0, 90.0, 238.0});
    camera.yaw = 0.8f;
    for (float pitch : {-glm::half_pi<float>(), glm::half_pi<float>()}) {
        camera.pitch = pitch;
        const auto view = camera.view();
        CHECK(near(glm::vec3(view * glm::vec4(camera.pos, 1.0f)), glm::vec3(0.0f)));
        CHECK(near(glm::vec3(view * glm::vec4(camera.forward(), 0.0f)), {0, 0, -1}));
        CHECK(near(glm::vec3(view * glm::vec4(camera.right(), 0.0f)), {1, 0, 0}));
    }
}

TEST_CASE("walk mode stays at eye height and ignores pitch") {
    Camera c;
    c.walk = true;
    c.pitch = -1.0f;                 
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
    const glm::ivec2 small = windowSize({1920, 1040}, false);                                     
    CHECK(small.y <= 1040 - 48);
    CHECK(small.x <= 1920);
    CHECK(float(small.x) / float(small.y) == doctest::Approx(16.0f / 9.0f).epsilon(0.01));
}

#include "car_camera.hpp"
#include "follow_camera.hpp"
#include "grid.hpp"
#include "spawn_view.hpp"

#include <glm/gtc/matrix_transform.hpp>

TEST_CASE("car cameras: first person inside, side beside, roadside waits then moves on") {
    const glm::vec3 half(0.9f, 0.75f, 2.3f);
                                                                                                
    const auto body = [](float z) {
        return glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.0f, z)) * glm::rotate(glm::mat4(1.0f), 3.14159265f, glm::vec3(0, 1, 0));
    };
    const glm::vec3 vel(0.0f, 0.0f, -15.0f);
    CarCamera c;
    c.select(CarCamera::View::FirstPerson);
    c.update(body(0.0f), half, vel, {}, 0.016f, {});
    CHECK(std::abs(c.pos.x) < half.x);
    CHECK(c.pos.y > half.y);
    CHECK(c.pos.y < 2.0f * half.y);
    CHECK(c.yaw == doctest::Approx(0.0f).epsilon(0.01));             
    c.update(body(0.0f), half, vel, {200.0f, 0.0f}, 0.016f, {});                                  
    CHECK(c.yaw > 0.3f);

    c.select(CarCamera::View::Side);
    c.update(body(0.0f), half, vel, {}, 0.016f, {});
    CHECK(std::abs(c.pos.x) > half.x + 1.0f);
    CHECK(std::abs(c.yaw) < 0.2f);

    c.select(CarCamera::View::Roadside);
    c.update(body(0.0f), half, vel, {}, 0.016f, {});
    const glm::vec3 first = c.pos;
    CHECK(first.z < -20.0f);                      
    CHECK(first.x > 5.0f);                                   
    CHECK(std::abs(std::remainder(c.yaw - 3.14159f, 6.2831853f)) < 0.6f);                            
    for (float z = 0.0f; z > -40.0f; z -= 1.0f) c.update(body(z), half, vel, {}, 0.066f, {});
    CHECK(c.pos == first);                                        
    c.update(body(-80.0f), half, vel, {}, 0.066f, {});
    CHECK(c.pos.z < -100.0f);                                              
                                                        
    c.select(CarCamera::View::Roadside);
    c.update(body(0.0f), half, vel, {}, 0.016f, [](glm::vec3, glm::vec3, float) { return 5.0f; });
    CHECK(glm::distance(c.pos, glm::vec3(0.0f, CarCamera::kHeight, 0.0f)) < 5.0f);
}

TEST_CASE("roadside camera keeps a planted point through low-speed drift and cell rebasing") {
    const double boundary = 15000.0 * grid::kCellSize;
    const auto origin = [](double x) { return grid::cellOrigin(grid::cellAt(x, 0.0)).x; };
    const auto body = [&](double x, float z) {
        return glm::translate(glm::mat4(1.0f), {float(x - origin(x)), 50.0f, z});
    };
    CarCamera c;
    c.select(CarCamera::View::Roadside);
    const glm::vec3 half(1.5f, 2.0f, 5.0f);
    const double x0 = boundary - 0.02, x1 = boundary + 0.02;
    c.update(body(x0, 0.0f), half, {0, 0, 1.99f}, {}, 0.016f, {});
    const glm::dvec3 planted = glm::dvec3(c.pos) + glm::dvec3(origin(x0), 0.0, 0.0);
    c.roadside->x += float(origin(x0) - origin(x1));
    c.update(body(x1, -25.0f), half, {0, 0, -2.01f}, {}, 0.016f, {});
    CHECK(glm::distance(planted, glm::dvec3(c.pos) + glm::dvec3(origin(x1), 0.0, 0.0)) < 0.001);

    for (const auto view : {CarCamera::View::FirstPerson, CarCamera::View::Side}) {
        c.select(view);
        c.update(body(x0, 0.0f), half, {}, {}, 0.016f, {});
        const double before = origin(x0) + double(c.pos.x);
        c.update(body(x1, 0.0f), half, {}, {}, 0.016f, {});
        CHECK(origin(x1) + double(c.pos.x) - before == doctest::Approx(0.04).epsilon(0.001));
    }
}

TEST_CASE("vehicle cameras: first person at the given eye (a cockpit, a cab), turned with the body") {
                                                                                                 
    const glm::mat4 body = glm::translate(glm::mat4(1.0f), glm::vec3(100.0f, 50.0f, 0.0f)) *
                           glm::rotate(glm::mat4(1.0f), -0.5235988f, glm::vec3(1, 0, 0));
    CarCamera c;
    c.select(CarCamera::View::FirstPerson);
    c.update(body, {0.9f, 0.8f, 7.4f}, {0.0f, 50.0f, 86.0f}, {}, 0.016f, {}, glm::vec3(0.0f, 2.3f, 4.7f));
    CHECK(near(c.pos, glm::vec3(body * glm::vec4(0.0f, 2.3f, 4.7f, 1.0f))));
    CHECK(c.pitch == doctest::Approx(0.5235988f).epsilon(0.01));                                  
}

TEST_CASE("both motorcycle grips stay in view and show the lean against a level horizon") {
    for (auto model : {gen::Model::CafeBike,gen::Model::CruiserBike,gen::Model::SuperBike})
    for (float grade : {-.06f,0.f,.06f})
    for (float lean : {-.81f,-.785f,-.5f,-.25f,0.f,.25f,.5f,.785f,.81f})
    for (auto shift:{glm::vec2{0,0},glm::vec2{0,1},glm::vec2{0,-1},glm::vec2{-1,0},glm::vec2{1,0},
                    glm::vec2{-.707f,.707f},glm::vec2{.707f,.707f},glm::vec2{-.707f,-.707f},glm::vec2{.707f,-.707f}}) {
        CAPTURE(model); CAPTURE(grade); CAPTURE(lean); CAPTURE(shift.x); CAPTURE(shift.y);
        const auto road=glm::rotate(glm::mat4(1),grade,glm::vec3(1,0,0));
        const auto body = glm::rotate(road, lean, glm::vec3(0,0,1));
        CarCamera cam;
        cam.select(CarCamera::View::FirstPerson);
        cam.update(body,gen::carHalfExtents(model),{},{},.016f,{},gen::carEye(model),true,gen::bike::viewShift(model,shift));
        Camera view;
        view.place(cam.pos);
        view.yaw=cam.yaw;
        view.pitch=cam.pitch;
        view.fovY=CarCamera::kBikeFov;
        const auto projection=view.proj(16.f/9.f)*view.view()*body;
        const auto grip=[&](float side) {
            const auto clip=projection*glm::vec4(gen::bike::arm(model,true,side).grip,1);
            CHECK(clip.w>Camera::kNear);
            CHECK(std::abs(clip.x)<clip.w);
            CHECK(std::abs(clip.y)<clip.w);
            return clip.y/clip.w;
        };
        const float delta=grip(1)-grip(-1);
        if (lean==0.f) CHECK(std::abs(delta)<.01f);
        else CHECK(delta/lean>.8f); // Projected grip separation per radian of bank.
        CHECK(cam.pitch==0.f);
    }
}

TEST_CASE("motorcycle visor follows a tuck and a lean back without nodding over a crest") {
    const auto model=gen::Model::SuperBike;
    const auto turn=glm::rotate(glm::mat4(1),.6f,glm::vec3(0,1,0));
    for (float angle:{-.55f,-.2f,0.f,.2f,.55f}) {
        const auto body=glm::rotate(turn,angle,glm::vec3(1,0,0));
        CarCamera cam;
        cam.select(CarCamera::View::FirstPerson);
        const auto pose=[&](float shift,glm::vec2 look={}) {
            cam.update(body,gen::carHalfExtents(model),{},look,.016f,{},gen::carEye(model),true,
                       gen::bike::viewShift(model,{0,shift}));
            return glm::transpose(glm::mat3(body))*cam.pos;
        };
        const auto back=pose(-1.f);
        const auto still=pose(0.f);
        const auto tuck=pose(1.f);
        CHECK(tuck.z>still.z+.05f);
        CHECK(back.z<still.z-.05f);
        CHECK(tuck.y<back.y);
        CHECK(cam.pitch==0.f);
        CHECK(cam.yaw==doctest::Approx(glm::pi<float>()-.6f));
        pose(1.f,{80,-40});
        pose(-1.f);
        CHECK(cam.pitch==doctest::Approx(.1f));
        CHECK(cam.yaw==doctest::Approx(glm::pi<float>()-.4f));
    }
}

TEST_CASE("follow camera, manual (first person on foot): moving sideways doesn't swing it") {
    FollowCamera f;
    f.manual = true;
    f.update({0, 0, 0}, {}, 0.0f, {}, 0.016f, {});
    for (int i = 0; i < 300; ++i) f.update({0, 0, 0}, {5.0f, 0.0f, 0.0f}, 0.0f, {}, 0.016f, {});                   
    CHECK(f.yaw == doctest::Approx(0.0f));
    f.manual = false;
    for (int i = 0; i < 300; ++i) f.update({0, 0, 0}, {5.0f, 0.0f, 0.0f}, 0.0f, {}, 0.016f, {});
    CHECK(f.yaw > 0.5f);                                          
}

TEST_CASE("population: spawns outside the final camera, with room for the actor") {
    Camera camera;
    camera.pos = {1024.0f, 20.0f, 2048.0f};
    const SpawnView normal(camera, 1.0f), wide(camera, 2.0f);
    const auto at = [&](glm::vec3 offset) { return camera.pos + offset; };
    CHECK_FALSE(normal.hidden(at({0, 0, -50}), 1.5f));
    CHECK(normal.hidden(at({0, 0, 50}), 1.5f));
    CHECK(normal.hidden(at({45, 0, -50}), 1.5f));
    CHECK_FALSE(wide.hidden(at({45, 0, -50}), 1.5f));
    CHECK_FALSE(normal.hidden(at({34, 0, -50}), 5.0f));                                       

    camera.lookAt(at({0, -50, 20}));
    CHECK_FALSE(SpawnView(camera, 1.0f).hidden(at({0, -50, 20}), 1.5f));
}

TEST_CASE("aircraft pass the fly-by camera and the same view key starts a fresh shot") {
    CarCamera c;
    c.select(CarCamera::View::Roadside);
    glm::mat4 body(1.0f);
    const glm::vec3 velocity(0, 0, 280);
    c.updateFlyBy(body, 5, velocity, 0, {});
    const auto start = c.pos;
    REQUIRE(start.z > 600);
    for (int tick = 0; tick < 240; ++tick) {
        body[3] += glm::vec4(velocity / 60.0f, 0);
        c.updateFlyBy(body, 5, velocity, 1.0f / 60.0f, {});
    }
    CHECK(c.pos.z - start.z == doctest::Approx(.12f * velocity.z * 4).epsilon(.001));
    CHECK(c.pos.z < body[3].z);
    Camera view;
    view.yaw = c.yaw, view.pitch = c.pitch;
    CHECK(near(view.forward(), glm::normalize(glm::vec3(body[3]) + glm::vec3(0, 1.8f, 0) - c.pos)));
    c.select(CarCamera::View::Roadside);
    c.updateFlyBy(body, 5, velocity, 0, {});
    CHECK(c.pos.z > body[3].z + 600);
}

TEST_CASE("pressing the chase key cycles car distances and preserves other vehicle views") {
    CarCamera c;
    using View = CarCamera::View;
    CHECK(c.range() == 7.5f);
    c.press(View::Behind, true);
    CHECK(c.behind());
    CHECK(c.range() == 12.5f);
    c.press(View::Behind, true);
    CHECK(c.range() == 7.5f);
    c.press(View::Side, true);
    CHECK_FALSE(c.behind());
    c.press(View::Behind, true);
    CHECK(c.view == View::Behind);
    c.press(View::Behind, false);
    CHECK(c.view == View::Behind);
}

TEST_CASE("a compressed follow arm never moves beyond the swept sphere hit") {
    FollowCamera c;
    c.snap({},0);
    for (float limit : {.19f, .02f, 0.f}) {
        c.update({}, {}, 0, {}, .016f, [=](glm::vec3,glm::vec3,float) { return limit; });
        CHECK(c.distance == doctest::Approx(limit));
        CHECK(glm::length(c.eye() - c.focus) <= limit + .00001f);
    }
    c.range = CarCamera::kFarRange;
    for (int i=0; i<480; ++i) c.update({}, {}, 0, {}, .016f, {});
    CHECK(c.distance == doctest::Approx(12.5f).epsilon(.001));
}

TEST_CASE("an outdoor eye clears the near terrain triangle above a dip at large coordinates") {
    terrain::Island land(42);
    land.setGroundProfile([](std::uint64_t, glm::dvec2 p) {
        const auto f = glm::fract(p / grid::kTileSize);
        return 12. - 6.*f.x*(1.-f.x);
    });
    Camera c;
    const glm::dvec3 eye(900004.012,11.6,-730001.257);
    c.place(eye);
    CHECK(land.ground({eye.x,eye.z}) < eye.y);
    c.keepAboveGround(land);
    CHECK(c.precisePosition().x == eye.x);
    CHECK(c.precisePosition().z == eye.z);
    CHECK(c.pos.y > 12.3f);
    c.place({eye.x,15.,eye.z});
    c.keepAboveGround(land);
    CHECK(c.pos.y == 15.f);
}

TEST_CASE("road demo: speed steps are reversible through slow motion and fast forward") {
    RoadDemo demo(plan42(),{0.,0.});
    REQUIRE(demo.ready());
    Camera camera;
    demo.advance(camera,0.);
    for(int i=0;i<60;++i) demo.advance(camera,.05);
    const double normal=demo.speed();
    REQUIRE(normal>0.);
    for(int i=0;i<4;++i) demo.changeSpeed(1);
    CHECK(demo.speed()==2.*normal);
    for(int i=0;i<44;++i) demo.changeSpeed(-1);
    CHECK(demo.speed()==normal/1024.);
    const double start=demo.distance();
    demo.advance(camera,.05);
    CHECK(demo.distance()-start==doctest::Approx(.05*demo.speed()));
    for(int i=0;i<40;++i) demo.changeSpeed(1);
    CHECK(demo.multiplier()==1.);

    for(int i=0;i<80;++i) demo.changeSpeed(1);
    const double fast=demo.distance();
    demo.advance(camera,.05);
    CHECK(demo.distance()-fast==doctest::Approx(.05*demo.speed()));
    CHECK(std::isfinite(camera.pitch+camera.yaw));
    const auto at=camera.precisePosition();
    for(int i=0;i<80;++i) demo.changeSpeed(-1);
    demo.advance(camera,.05);
    const auto next=camera.precisePosition();
    CHECK(glm::distance(glm::dvec2(at.x,at.z),glm::dvec2(next.x,next.z))<2.22);
    demo.changeSpeed(-1);
    const auto factor=demo.multiplier();
    demo.restart({0.,0.});
    CHECK(demo.multiplier()==factor);
    CHECK(demo.distance()==0.);

    // Far beyond one map length per frame, then straight back to slow motion.
    for(int i=0;i<256;++i) demo.changeSpeed(1);
    demo.advance(camera,.05);
    CHECK(demo.distance()>1.e15);
    CHECK(std::isfinite(glm::length(camera.precisePosition())));
    CHECK(std::isfinite(camera.pitch+camera.yaw));
    for(int i=0;i<256;++i) demo.changeSpeed(-1);
    CHECK(demo.multiplier()==factor);
    const auto here=camera.precisePosition();
    demo.advance(camera,.05);
    const auto there=camera.precisePosition();
    CHECK(glm::distance(glm::dvec2(here.x,here.z),glm::dvec2(there.x,there.z))<.03);
}

TEST_CASE("vehicle cameras: look straight back over either shoulder at the same seated eye") {
    const auto body=glm::rotate(glm::mat4(1),.63f,glm::vec3(0,1,0));
    for (auto eye:{gen::carEye(gen::Model::Saetta),gen::craftSpec(gen::Craft::Widebody).eye}) {
        for (auto side:{-1.f,1.f}) {
            CarCamera cam;
            cam.select(CarCamera::View::FirstPerson);
            cam.update(body,{},{},{1900*side,0},.016f,{},eye);
            Camera view;
            view.yaw=cam.yaw;
            view.pitch=cam.pitch;
            CHECK(near(cam.pos,glm::mat3(body)*eye));
            CHECK(near(view.forward(),-glm::vec3(body[2])));
            CHECK(cam.lookYaw*side==doctest::Approx(glm::radians(180.f)));
            cam.update(body,{},{},{},1.5f,{},eye);
            CHECK(std::abs(cam.lookYaw)<1.f);
        }
    }
}

TEST_CASE("wheelie visor rises and reaches ahead along the horizon, then settles") {
    const auto flat=glm::mat4(1);
    CHECK(gen::bike::wheelieVisor(flat)==glm::vec3(0));
    const auto body=glm::rotate(flat,-.86f,glm::vec3(1,0,0));
    const auto lift=glm::mat3(body)*gen::bike::wheelieVisor(body);
    CHECK(lift.y==doctest::Approx(.245f));
    CHECK(lift.z==doctest::Approx(.105f));
    const auto turned=glm::rotate(flat,1.3f,glm::vec3(0,1,0))*body;
    const auto offset=glm::mat3(turned)*gen::bike::wheelieVisor(turned);
    CHECK(glm::distance(offset,glm::vec3(.105f*std::sin(1.3f),.245f,.105f*std::cos(1.3f)))<1.e-5f);
}
