#include "crowd/crowd.hpp"
#include "crowd/sidewalks.hpp"
#include "crowd/walker.hpp"
#include "gen/square.hpp"
#include "shared_plan.hpp"

#include <doctest.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>

#include <cmath>
#include <functional>

namespace {

const traffic::Lanes& walks42() {
    static const traffic::Lanes g = crowd::buildSidewalks(plan42());
    return g;
}

}              

TEST_CASE("sidewalks: walkways on the sidewalks, joined round corners and over crossings") {
    const traffic::Lanes& g = walks42();
    REQUIRE(g.lanes.size() > 400);
    int ways = 0, stuck = 0, crossings = 0;
    for (const traffic::Lane& l : g.lanes) {
        REQUIRE(l.pts.size() >= 2);
        if (l.link) {
            crossings += l.crossing;
            CHECK(l.length() < 31.0);
            continue;
        }
        ++ways;
        stuck += l.next.empty();
    }
    MESSAGE(ways, " walkways, ", g.lanes.size() - std::size_t(ways), " links, ", crossings, " crossings, ", stuck, " stuck");
    CHECK(crossings > 50);
    CHECK(stuck < ways / 50);                                  

                                                                                         
    const std::vector<town::Road>& roads = plan42().roads().roads;
    int checked = 0;
    for (std::size_t i = 0; i < g.lanes.size() && checked < 200; ++i) {
        const traffic::Lane& l = g.lanes[i];
        if (l.link || l.length() < 20.0) continue;
        const glm::dvec2 p = l.point(l.length() * 0.5);
        double best = 1e18, want = 0.0;
        for (const town::Road& r : roads)
            for (std::size_t k = 1; k < r.pts.size(); ++k) {
                const glm::dvec2 a = r.pts[k - 1], ab = r.pts[k] - a;
                const double t = glm::clamp(glm::dot(p - a, ab) / glm::dot(ab, ab), 0.0, 1.0);
                const double d = glm::length(a + ab * t - p);
                if (d < best) best = d, want = r.width * 0.5 + r.sidewalk * 0.5;
            }
        CHECK(best == doctest::Approx(want).epsilon(0.15));
        ++checked;
    }
    CHECK(checked > 100);
}

namespace {

using crowd::Walker;
using crowd::WalkerState;

traffic::Lane lane(std::vector<glm::dvec2> pts, bool link, bool crossing, float roadSide, std::vector<int> next) {
    traffic::Lane l;
    l.pts = std::move(pts);
    traffic::measure(l);
    l.link = link, l.crossing = crossing, l.roadSide = roadSide, l.next = std::move(next);
    l.halfWidth = link ? 0.6 : 1.5;
    return l;
}

                                                                                        
                                                                                            
                                                                                  
const traffic::Lanes& loop() {
    static const traffic::Lanes g = [] {
        traffic::Lanes g;
        g.lanes = {lane({{0, 0}, {60, 0}}, false, false, 1.0f, {1}), lane({{60, 0}, {60, 15}}, true, true, 0.0f, {2}),
                   lane({{60, 15}, {0, 15}}, false, false, 1.0f, {3}),
                   lane({{0, 15}, {-20, 15}, {-20, 0}, {0, 0}}, true, false, 0.0f, {0})};
        for (const int i : {0, 2}) g.byCell[grid::key(grid::cellAt(30.0, 0.0))].push_back(i);
        return g;
    }();
    return g;
}

traffic::Obstacle car(glm::vec2 pos, glm::vec2 vel) {
    const glm::vec2 f = glm::length(vel) > 0.0f ? glm::normalize(vel) : glm::vec2(1, 0);
    return {pos, f, vel, 2.3f, 0.9f, 0.0f};
}

void run(Walker& w, std::vector<traffic::Obstacle>& cars, float seconds, const std::function<void(float)>& each = {}) {
    crowd::Threats t;
    t.cars = &cars;
    for (float time = 0.0f; time < seconds; time += 1.0f / 30.0f) {
        if (each) each(time);
        w.update(t, 1.0f / 30.0f);
        w.keepOutOfCars(t);
    }
}

                                                         
float inside(const traffic::Obstacle& c, glm::vec2 p) {
    const glm::vec2 d = p - c.pos, r(-c.forward.y, c.forward.x);
    return std::min(c.halfLength - std::abs(glm::dot(d, c.forward)), c.halfWidth - std::abs(glm::dot(d, r)));
}

}              

TEST_CASE("sidewalks: from the walkways along a square's front, loops through it and back") {
    const traffic::Lanes& g = walks42();
    int squares = 0, served = 0;
    for (const town::Plot& plot : plan42().plots()) {
        if (!plot.square) continue;
        ++squares;
        const auto inside = [&](glm::dvec2 p) {
            const glm::dvec2 d = p - plot.centre, h = plot.size * 0.5;
            return std::abs(glm::dot(d, plot.right())) < h.x && std::abs(glm::dot(d, plot.front)) < h.y;
        };
                                                                                                
        bool found = false;
        for (const traffic::Lane& l : g.lanes) {
            if (l.link) continue;
            for (const int k : l.next) {
                const traffic::Lane& link = g.lanes[std::size_t(k)];
                REQUIRE(link.link);
                CHECK(glm::length(link.pts.front() - l.pts.back()) < 1e-6);                               
                const traffic::Lane& loop = g.lanes[std::size_t(link.next[0])];
                if (loop.link || !inside(loop.point(loop.length() * 0.5))) continue;
                CHECK(loop.next.size() >= 2);                                            
                for (const int b : loop.next) CHECK(!g.lanes[std::size_t(g.lanes[std::size_t(b)].next[0])].link);
                found = true;
            }
        }
        served += found;
        if (!found) {
            const auto layout = gen::squareLayout(plot);
            const auto entry = gen::onPlot(plot, layout.loops[0].front());
            bool accessible = false;
            for (const auto& lane : g.lanes) {
                if (lane.link) continue;
                for (std::size_t k = 1; k < lane.pts.size(); ++k) {
                    const auto a = lane.pts[k - 1], d = lane.pts[k] - a;
                    if (glm::dot(d, d) == 0.0) continue;
                    const double u = glm::clamp(glm::dot(entry - a, d) / glm::dot(d, d), 0.0, 1.0);
                    const double along = lane.at[k - 1] + u * glm::length(d);
                    accessible = accessible || (glm::distance(entry, a + u * d) < 5.75 &&
                                                along > 1.25 && along < lane.length() - 1.25);
                }
            }
            CAPTURE(plot.centre.x);
            CAPTURE(plot.centre.y);
            CHECK_FALSE(accessible);
        }
    }
    MESSAGE(served, " of ", squares, " squares reached from the sidewalks");
    REQUIRE(squares > 10);
    CHECK(served > squares / 2);
}

TEST_CASE("crowd: bullet hits keep pedestrians down past the recovery window") {
    static const People variants(42);
    phys::World world;
    JPH::BodyCreationSettings floor(new JPH::BoxShape(JPH::Vec3(50, 1, 50)), JPH::RVec3(0, -1, 0),
                                    JPH::Quat::sIdentity(), JPH::EMotionType::Static, phys::layers::kStatic);
    world.bodies().CreateAndAddBody(floor, JPH::EActivation::DontActivate);
    crowd::Crowd people(variants, world, 42);
    people.setWalks(std::make_shared<traffic::Lanes>(loop()));
    people.stepOut({10, 0, 0}, 0, 0);
    JPH::BodyID body;
    glm::vec3 hit;
    REQUIRE(world.castRay({10, 1.2f, -3}, {0, 0, 1}, 5, body, hit));
    bool bullet = false, hitWhileDown = false;
    SUBCASE("a standing pedestrian is shot") { bullet = true; }
    SUBCASE("a pedestrian already on the ground is shot") { hitWhileDown = true; }
    SUBCASE("a non-bullet knockdown still recovers") {}
    REQUIRE(people.hit(body, hit, {0, 0, 1}, bullet));

    const auto tick = [&] {
        people.update({30, 0, -12}, {}, {}, [](glm::dvec2) { return true; }, {}, phys::World::kStep, true);
        world.step();
    };
    tick();
    REQUIRE(people.ragdolls() == 1);
    if (hitWhileDown) {
        REQUIRE(world.castRay({10, 1.2f, -3}, {0, 0, 1}, 5, body, hit));
        REQUIRE(people.hit(body, hit, {0, 0, 1}, true));
    }
    for (int i = 0; i < int(12.0f / phys::World::kStep); ++i) tick();
    CHECK(people.ragdolls() == int(bullet || hitWhileDown));
    CHECK(people.walker(0).down() == (bullet || hitWhileDown));
}

TEST_CASE("walker: walks the loop, keeping right") {
    Walker w(loop(), 0, 5.0, 1);
    std::vector<traffic::Obstacle> none;
    float minZ = 1e9f;
    int crossed = 0;
    run(w, none, 300.0f, [&](float) {
        CHECK(w.state() == WalkerState::Walk);
        if (w.lane() == 0) minZ = std::min(minZ, w.pos().y);
        crossed += w.lane() == 1 && w.pos().y > 7.0f;
    });
    CHECK(crossed > 0);
    CHECK(minZ > 0.1f);                                                                           
    CHECK(minZ < 1.5f);
}

TEST_CASE("crowd: flame makes a pedestrian flee, collapse and stay down") {
    static const People variants(42);
    phys::World world;
    JPH::BodyCreationSettings floor(new JPH::BoxShape(JPH::Vec3(50, 1, 50)), JPH::RVec3(0, -1, 0),
                                    JPH::Quat::sIdentity(), JPH::EMotionType::Static, phys::layers::kStatic);
    world.bodies().CreateAndAddBody(floor, JPH::EActivation::DontActivate);
    crowd::Crowd people(variants, world, 42);
    people.setWalks(std::make_shared<traffic::Lanes>(loop()));
    people.stepOut({10, 0, 0}, 0, 0);
    JPH::BodyID body;
    glm::vec3 hit;
    REQUIRE(world.castRay({10, 1.2f, -3}, {0, 0, 1}, 5, body, hit));
    people.ignite(body, {10, 1.2f, -3});
    CHECK(people.walker(0).state() == WalkerState::Flee);
    for (int i = 0; i < 720; ++i) {
        people.update({10, 0, -3}, {}, {}, [](glm::dvec2) { return true; }, {}, phys::World::kStep, true);
        world.step();
        if (i == 179) CHECK(people.ragdolls() == 1);
    }
    CHECK(people.walker(0).down());
    CHECK(people.ragdolls() == 1);
}

TEST_CASE("walker: waits at a crossing for a car, then goes") {
    Walker w(loop(), 0, 55.0, 2);
    std::vector<traffic::Obstacle> cars = {car({20, 4.5f}, {0, 0})};
    bool waited = false;
    run(w, cars, 30.0f, [&](float time) {
        cars[0].pos.x = 20.0f + 8.0f * std::max(time - 8.0f, 0.0f);                                   
        cars[0].vel = {time > 8.0f ? 8.0f : 0.0f, 0.0f};
        if (time > 2.0f && time < 8.0f && w.state() == WalkerState::Wait) waited = true;
    });
    CHECK(!waited);                                               
    Walker v(loop(), 0, 55.0, 2);
    std::vector<traffic::Obstacle> coming = {car({-30, 4.5f}, {8, 0})};
    bool held = false;
    run(v, coming, 20.0f, [&](float time) {
        coming[0].pos.x = -30.0f + 8.0f * time;
        held = held || v.state() == WalkerState::Wait;
        if (v.lane() == 1) CHECK(coming[0].pos.x > 60.0f);                      
    });
    CHECK(held);
    CHECK((v.lane() == 2 || v.lane() == 3));
}

TEST_CASE("walker: cars are solid: walks round a stopped one, shoved by a slow one") {
    SUBCASE("round a car standing across the walkway") {
        Walker w(loop(), 0, 5.0, 6);
        std::vector<traffic::Obstacle> cars = {car({30.0f, 0.8f}, {0, 0})};
        cars[0].forward = {0.0f, 1.0f};                              
        float deepest = -1e9f;
        run(w, cars, 40.0f, [&](float) { deepest = std::max(deepest, inside(cars[0], w.pos())); });
        CHECK(deepest < 0.0f);
        CHECK((w.lane() != 0 || w.pos().x > 40.0f));                
    }
    SUBCASE("pushed along by a car creeping into them") {
        Walker w(loop(), 0, 30.0, 7);
        const glm::vec2 start = w.pos();
        std::vector<traffic::Obstacle> cars = {car(start + glm::vec2(0.0f, -4.0f), {0.0f, 0.8f})};
        float deepest = -1e9f;
        run(w, cars, 4.0f, [&](float time) {
            cars[0].pos = start + glm::vec2(0.0f, -4.0f + 0.8f * time);
            deepest = std::max(deepest, inside(cars[0], w.pos()));
        });
        CHECK(deepest < 0.0f);
        CHECK(w.state() != WalkerState::Down);                                
    }
}

TEST_CASE("walker: dodges a car at the kerb, flees one on the sidewalk, knocked down gets up") {
    std::vector<traffic::Obstacle> none;
    SUBCASE("dodge") {
        Walker w(loop(), 0, 5.0, 3);
        const float z0 = w.pos().y;
        std::vector<traffic::Obstacle> cars = {car({-20, 2.5f}, {6, 0})};
        float least = z0;
        run(w, cars, 4.0f, [&](float time) {
            cars[0].pos.x = -20.0f + 6.0f * time;
            least = std::min(least, w.pos().y);
        });
        CHECK(least < z0 - 0.5f);                            
    }
    SUBCASE("flee") {
        Walker w(loop(), 0, 30.0, 4);
        std::vector<traffic::Obstacle> cars = {car({10, 0.5f}, {12, 0})};
        bool fled = false;
        run(w, cars, 1.0f, [&](float time) {
            cars[0].pos.x = 10.0f + 12.0f * time;
            fled = fled || w.state() == WalkerState::Flee;
        });
        CHECK(fled);
    }
    SUBCASE("down, get up, carry on") {
        Walker w(loop(), 0, 30.0, 5);
        std::vector<traffic::Obstacle> cars = {car(w.pos() - glm::vec2(1.0f, 0.0f), {10, 0})};
        crowd::Threats t;
        t.cars = &cars;
        w.update(t, 1.0f / 30.0f);
        CHECK(w.state() == WalkerState::Down);
        CHECK(w.knockedThisFrame());
        CHECK(w.motion().act == anim::Act::Down);
        run(w, none, Walker::kDownTime + 0.2f);
        CHECK(w.state() == WalkerState::GetUp);
        run(w, none, Walker::kGetUpTime + 10.0f);
        CHECK(w.state() == WalkerState::Walk);
        CHECK(std::abs(w.pos().y) < 1.6f);                        
    }
}

TEST_CASE("footfall: crowds downtown and in the small centres, a few in residential streets, hardly any in the country" * doctest::test_suite("full")) {
    const town::Plan& plan = plan42();
                                                                                                
    float city = 0.0f, homes = 0.0f, squares = 0.0f;
    int nc = 0, nh = 0, ns = 0;
    for (const town::Plot& p : plan.plots()) {
        const glm::dvec2 front = p.centre + p.front * (p.size.y * 0.5 + 2.0);
        const float f = crowd::footfall(plan, front);
        if (p.square) squares += f, ++ns;
        else if (p.zone == grid::Zone::Downtown) city += f, ++nc;
        else if (p.zone == grid::Zone::Residential) homes += f, ++nh;
    }
    city /= float(nc), homes /= float(nh), squares /= float(ns);
    float country = 0.0f;
    int nf = 0;
    for (int i = 0; i < 64; ++i) {                              
        const glm::dvec2 p(-3000.0 + 90.0 * (i % 8), 1200.0 + 90.0 * (i / 8));
        if (plan.region(p).hood >= 0 || plan.island().shore(p) < 0.0) continue;
        country += crowd::footfall(plan, p), ++nf;
    }
    REQUIRE(nf > 10);
    country /= float(nf);
    MESSAGE("footfall: city " << city << ", homes " << homes << ", squares " << squares << ", country " << country);
    CHECK(city > 0.9f);
    CHECK(homes < 0.35f);
    CHECK(homes > 0.15f);
    CHECK(squares > homes + 0.4f);
    CHECK(country < 0.05f);
                                                                                                 
    CHECK(crowd::Crowd::target(city) >= 36);
    CHECK(crowd::Crowd::target(homes) <= 12);
    CHECK(crowd::Crowd::target(country) == 1);
}

TEST_CASE("an armed pedestrian draws, pursues, fires and gives up when far away") {
    std::uint64_t seed = 0;
    while (rng::hash(seed, std::uint64_t(1), 0xA60) % 100 >= 24) ++seed;
    phys::World world;
    People people(seed);
    crowd::Crowd crowd(people, world, seed);
    crowd.setWalks(std::make_shared<traffic::Lanes>(walks42()));
    crowd.stepOut({15, 0, 0}, 0.0f, 1);
    world.step();
    CHECK(crowd.hostiles() == 0);
    crowd.provoke({0, 1, 0});
    REQUIRE(crowd.hostiles() == 1);
    const auto loaded = [](glm::dvec2) { return true; };
    for (int i = 0; i < 30; ++i) {
        crowd.update({0, 0, 0}, {}, {}, loaded, {}, 1.0f / 60.0f, true);
        world.step();
    }
    REQUIRE(crowd.walker(0).state() == WalkerState::Pursue);
    CHECK(crowd.walker(0).pos().x < 14.0f);
    CHECK_FALSE(crowd.takeShots().empty());
    std::vector<weapons::Draw> guns;
    crowd.weaponsDraws(guns);
    CHECK(guns.size() == 1);
    crowd.update({125, 0, 0}, {}, {}, loaded, {}, 1.0f / 60.0f, true);
    CHECK(crowd.hostiles() == 0);
}

TEST_CASE("promenade: shopping walks are connected to the public sidewalk") {
    const auto& g=walks42();
    const auto& plots=plan42().plots();
    const auto n=std::count_if(plots.begin(),plots.end(),[](auto& p){return p.site==town::PublicSite::Paseo;});
    MESSAGE(g.promenades.size()," shopping loops across ",n," streets");
    REQUIRE_FALSE(g.promenades.empty());
    for(int id:g.promenades) {
        const auto& l=g.lanes[id];
        CHECK(l.length()>55.);
        CHECK_FALSE(l.next.empty());
        CHECK(l.pts.front()==l.pts.back());
    }
}
