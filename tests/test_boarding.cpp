#include "boarding.hpp"
#include "boarding_view.hpp"
#include "gen/car.hpp"
#include "gen/car_shape.hpp"
#include "gen/car_driver.hpp"
#include "people.hpp"
#include "anim/mount.hpp"
#include "crowd/crowd.hpp"

#include <doctest.h>

#include <glm/gtc/matrix_transform.hpp>

#include <cmath>

using boarding::Sequence;
using boarding::Stage;
using gen::Model;

namespace {

bool outside(glm::vec3 p, glm::vec3 h, float margin) {
    return std::abs(p.x) > h.x + margin || std::abs(p.z) > h.z + margin;
}

                                                                       
template <typename F>
void run(Sequence& s, F&& each) {
    for (int i = 0; i < 1200 && !s.seated() && !s.done(); ++i) {
        s.update(1.0f / 60.0f);
        each(s);
    }
}

}              

TEST_CASE("boarding: round the car to the driver's door, in, the door shut behind") {
    for (Model m : {Model::Sedan, Model::Coupe, Model::Suv, Model::Hatchback, Model::Estate,
                    Model::Executive, Model::Pickup, Model::Van, Model::BoxVan}) {
        CAPTURE(int(m));
        const glm::vec3 h = gen::carHalfExtents(m);
        for (const glm::vec3 from : {glm::vec3(h.x + 1.0f, 0.0f, 0.3f), glm::vec3(-h.x - 1.2f, 0.0f, -1.0f),
                                     glm::vec3(0.2f, 0.0f, h.z + 1.0f), glm::vec3(-h.x - 0.5f, 0.0f, h.z + 0.5f)}) {
            Sequence s = Sequence::in(m, from, false);
            CHECK(s.stage() == Stage::Walk);
            CHECK(s.door() == 0.0f);
            float t = 0.0f, opened = 0.0f;
            run(s, [&](const Sequence& q) {
                t += 1.0f / 60.0f;
                opened = std::max(opened, q.door());
                if (q.stage() == Stage::Walk) CHECK(outside(q.player().at, h, 0.3f));                          
                CHECK(!q.driver());
            });
            CHECK(s.seated());
            CHECK(opened == doctest::Approx(1.0f));
            CHECK(s.door() == 0.0f);
            CHECK(t < 16.0f / boarding::kWalk + 2.5f);
            const boarding::Person p = s.player();
            CHECK(p.act == anim::Act::Sit);
            CHECK(glm::distance(p.at, gen::carCabin(m).seat) < 1e-4f);
        }
    }
}

TEST_CASE("boarding: the stand clear of the door's swing, the pulled driver clear of the player") {
    for (Model m : {Model::Sedan, Model::Coupe, Model::Suv, Model::Hatchback, Model::Estate,
                    Model::Executive, Model::Pickup, Model::Van, Model::BoxVan}) {
        CAPTURE(int(m));
        const glm::vec3 h = gen::carHalfExtents(m);
        Sequence s = Sequence::in(m, Sequence::seated(m).standing(), true);
        CHECK(outside(s.standing(), h, 0.1f));
        CHECK(outside(s.pulledTo(), h, 0.4f));
        CHECK(glm::distance(s.standing(), s.pulledTo()) > 0.55f);
                                                          
        const gen::CarCabin c = gen::carCabin(m);
        const glm::mat4 open = gen::carDoorFrame(m, 0, 1.0f);
        const glm::vec3 edge(open * glm::vec4(c.hinge.x, 0.0f, c.doorBack, 1.0f));
        for (float u = 0.0f; u <= 1.0f; u += 0.05f) {
            const glm::vec3 q = glm::mix(c.hinge, edge, u);
            CHECK(glm::length(glm::vec2(q.x - s.standing().x, q.z - s.standing().z)) > 0.35f);
        }
        int handed = 0;
        bool sawDriver = false;
        run(s, [&](Sequence& q) {
            if (q.driver()) {
                sawDriver = true;
                CHECK(q.stage() == Stage::PullOut);
            }
            if (q.takeDriverOut()) ++handed;
        });
        CHECK(sawDriver);
        CHECK(handed == 1);
        CHECK(s.seated());
    }
}

TEST_CASE("boarding: out of the seat to beside the door, the door shut") {
    const glm::vec3 h = gen::carHalfExtents(Model::Sedan);
    Sequence s = Sequence::out(Model::Sedan);
    float opened = 0.0f;
    run(s, [&](const Sequence& q) { opened = std::max(opened, q.door()); });
    CHECK(s.done());
    CHECK(opened == doctest::Approx(1.0f));
    CHECK(s.door() == 0.0f);
    CHECK(outside(s.player().at, h, 0.1f));
    CHECK(s.player().act == anim::Act::None);
}

namespace {

constexpr Model enclosed[]{Model::Sedan, Model::Coupe, Model::Suv, Model::Van, Model::BoxVan,
    Model::Hatchback, Model::Estate, Model::Pickup, Model::Executive, Model::Taxi,
    Model::HatchUpright, Model::CoupeShort, Model::Saetta, Model::Semi};

} // namespace

TEST_CASE("boarding: windscreen height and sight lines over dash and steering rim") {
    for (auto m : enclosed) {
        CAPTURE(int(m));
        const auto s = gen::car_detail::shapeOf(m);
        const auto c = gen::carCabin(m);
        const auto eye = gen::carEye(m);
        const auto wheel = gen::carSteeringFrame(m, 0.f);
        float high = 0.f, low = 10.f;
        for (const auto& v : gen::carMesh(m, 0)) {
            if (v.material != std::uint32_t(Material::CarGlass) || v.windowId != 1u) continue;
            high = std::max(high, v.pos.y);
            low = std::min(low, v.pos.y);
        }
        CHECK(high - low > .33f);
        CHECK(high - low < (s.tractor ? .81f : !s.rearGlass ? .56f : .45f));
        CHECK(high - eye.y > .12f);
        CHECK(eye.y - low > .16f);
        CHECK(eye.y - wheel[3].y > gen::kSteeringRim + .06f);
        CHECK(c.headroom > .87f);
    }
}

TEST_CASE("boarding: all driver heads stay upright and clear of the headliner at full size") {
    using namespace anim::bone;
    const People people(42);
    for (int v = 0; v < People::kVariants; ++v) {
        CAPTURE(v);
        const auto& rig = people.rig(v);
        anim::Animator animator(rig);
        animator.update({.act=anim::Act::Sit}, .15f);
        const auto bones = anim::globals(rig, animator.pose());
        std::vector<glm::mat4> skin;
        auto measure = [&](const auto& nodes, auto&& sample) {
            anim::skinMatrices(rig, nodes, glm::mat4(1), skin);
            for (auto mesh : {&rig.vertices, &people.close()[std::size_t(v)]})
                for (const auto& vertex : *mesh) {
                    if (vertex.pos.y < people.look(v).build.height * .8f) continue;
                    glm::vec3 p{};
                    for (int i = 0; i < 4; ++i)
                        if (vertex.weights[i] > 0.f)
                            p += glm::vec3(skin[vertex.joints[i]] * glm::vec4(vertex.pos,1)) * vertex.weights[i];
                    sample(p);
                }
        };
        float crown = 0.f;
        measure(bones, [&](glm::vec3 p) { crown = std::max(crown, p.y); });
        REQUIRE(crown > .80f);
        for (auto m : enclosed) {
            CAPTURE(int(m));
            auto nodes = bones;
            const auto c = gen::carCabin(m);
            const auto s = gen::car_detail::shapeOf(m);
            gen::car_detail::fitDriver(nodes, glm::vec3(nodes[Hips][3]), glm::vec3(nodes[Head][3]), crown - c.headroom);
            gen::car_detail::fitLegs(nodes, c.floor - c.seat.y);
            CHECK(nodes[FootL][3].y + c.seat.y - c.floor > .1f);
            CHECK(nodes[FootR][3].y + c.seat.y - c.floor > .1f);
            CHECK(glm::mat3(nodes[Head]) == glm::mat3(bones[Head]));
            CHECK(glm::distance(nodes[Hips][3], nodes[Head][3]) ==
                  doctest::Approx(glm::distance(bones[Hips][3], bones[Head][3])));
            CHECK(bones[Hips][3].y - nodes[Hips][3].y < .06f);
            float clearance = 10.f;
            measure(nodes, [&](glm::vec3 p) {
                if (p.y + c.seat.y < s.belt) return;
                const float roof = gen::car_detail::sectionAt(s, c.seat.z - p.z).roof;
                clearance = std::min(clearance, roof - c.seat.y - p.y);
            });
            CHECK(clearance > .055f);
        }
    }
}

TEST_CASE("a bike takeover has one shove, a leg over the saddle and no car doors") {
    const People people(42);
    for (auto m:{Model::CafeBike,Model::SuperBike,Model::CruiserBike}) for (bool occupied:{false,true}) {
        auto seq=Sequence::in(m,{-1.6f,0,-.8f},occupied);
        bool shove=false,clear=false,land=false;
        int throws=0;
        run(seq,[&](const Sequence& step) {
            REQUIRE(step.door()==0.f);
            if (step.driver()) shove=true;
            if (seq.takeDriverOut()) { ++throws; CHECK(shove); }
            if (step.stage()!=Stage::In) return;
            const auto pose=anim::mount::nodes(m,people.look(0).build,step.player().phase);
            const auto boot=glm::vec3(pose[anim::bone::FootR][3]);
            if (std::abs(boot.x)<.12f && boot.y>gen::bike::saddle(m).y+.15f) clear=true;
            if (boot.x<-.23f && boot.y<.5f) land=true;
            for (const auto& joint:pose) REQUIRE(std::isfinite(glm::determinant(joint)));
        });
        CHECK(seq.seated());
        CHECK(shove==occupied);
        CHECK(throws==int(occupied));
        CHECK(clear);
        CHECK(land);
    }
}

TEST_CASE("helmeted traffic riders fall off the far side even without a pavement") {
    People people(42);
    for (bool pavement:{false,true}) {
        phys::World w;
        crowd::Crowd riders(people,w,42);
        auto walks=std::make_shared<traffic::Lanes>();
        if (pavement) {
            auto& lane=walks->lanes.emplace_back();
            lane.pts={{-10,0},{10,0}};
            lane.at={0,20};
        }
        riders.setWalks(walks);
        const auto id=People::rider(4);
        const auto pose=anim::mount::nodes(Model::CafeBike,people.look(id).build,1,1);
        riders.throwRider(id,glm::mat4(1),pose,{});
        REQUIRE(riders.ragdolls()==1);
        for (int i=0;i<8;++i) w.step();
        std::vector<int> variants;
        std::vector<glm::dvec3> feet;
        std::vector<glm::mat4> joints;
        riders.draws(variants,feet,joints);
        REQUIRE(variants.size()==1);
        CHECK(variants.front()==id);
        CHECK(int(joints.size())==people.joints());
        CHECK(feet.front().x< -1.06);
        CHECK(feet.front().x> -3.);
    }
}

TEST_CASE("boarding: Shift changes pace mid-approach without speeding up the door or snapping at bumpers") {
    for (const auto m:{Model::Sedan,Model::BoxVan,Model::Saetta,Model::Suv})
        for (const float side:{-1.f,1.f}) {
            const auto h=gen::carHalfExtents(m);
            const glm::vec3 from{-h.x-.9f,0,side*.4f};
            auto walk=Sequence::in(m,from,false),fast=walk;
            int frames=0;
            while (fast.stage()==Stage::Walk && ++frames<600) {
                auto p=fast.player();
                const bool shift=frames>10 && frames%40!=0;
                fast.update(1.f/60.f,shift);
                walk.update(1.f/60.f);
                auto q=fast.player();
                CHECK(glm::distance(p.at,q.at)<.085f);
                CHECK(std::abs(std::remainder(p.yaw-q.yaw,6.2831853f))<.32f);
                if (fast.stage()==Stage::Walk) {
                    CHECK(outside(q.at,h,.3f));
                    CHECK(q.speed==(shift ? boarding::kRun : boarding::kWalk));
                }
            }
            REQUIRE(fast.stage()==Stage::Open);
            CHECK(walk.stage()==Stage::Walk);
            auto copy=fast;
            fast.update(.22f,true);
            copy.update(.22f,false);
            CHECK(copy.door()==fast.door());
            CHECK(fast.door()==doctest::Approx(.5f).epsilon(.12f));
        }
}

TEST_CASE("boarding: the bike approach keeps a steady camera through the leg swing even far from home") {
    constexpr float dt=1.f/60.f;
    float largest=0.f;
    for (bool run:{false,true}) for (bool occupied:{false,true}) for (double remote:{0.,3300000.}) {
        const glm::dvec3 centre(remote+.08,7.,-remote+.11);
        const glm::dvec3 origin(remote,0,-remote);
        const auto parked=glm::translate(glm::mat4(1),glm::vec3(centre-origin));
        const auto height=gen::carHalfExtents(Model::SuperBike).y*2.f+.5f;
        const glm::vec3 from(-1.65f,0.f,.15f);
        auto mount=Sequence::in(Model::SuperBike,from,occupied);
        FollowCamera view;
        view.snap(glm::vec3(parked[3])+from,1.1f);
        view.still=9.f;
        float travel=0.f;
        for (int i=0;i<420 && !mount.seated();++i) {
            const auto eye=view.eye();
            mount.update(dt,run);
            if (!mount.seated()) {
                boarding::followBike(view,mount.player(),parked,height,7.5f,{},dt,{});
                CHECK(view.yaw==doctest::Approx(1.1f));
            } else {
                view.height=height;
                view.range=7.5f;
                view.update(glm::vec3(parked[3]),{},0.f,{},dt,{});
            }
            const auto delta=glm::distance(eye,view.eye());
            largest=std::max(largest,delta);
            travel+=delta;
            CHECK(delta<.1f);
            CHECK(view.focus.y<centre.y+std::max(height,1.6f)+.005);
        }
        CHECK(mount.seated());
        CHECK(travel>1.5f);
        CHECK(travel<8.f);
    }
    MESSAGE("Largest 60 Hz eye step during approach and seating ",largest," m");
}
