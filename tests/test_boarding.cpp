#include "boarding.hpp"
#include "gen/car.hpp"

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
