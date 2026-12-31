                                                                                      
#include "missions/cup.hpp"
#include "missions/director.hpp"
#include "missions/givers.hpp"
#include "plan.hpp"
#include "shared_plan.hpp"
#include "save_data.hpp"
#include <fstream>
#include <chrono>

#include <doctest.h>

#include <algorithm>
#include <filesystem>

using namespace missions;

namespace {

Status statusAt(glm::dvec2 p) {
    Status s;
    s.at = p;
    s.vehicle = 17u;
    return s;
}

}              

TEST_CASE("missions: givers stand at the offered starts near the player, in their series' look") {
    const std::filesystem::path file = std::filesystem::temp_directory_path() / "town_givers_test.sqlite3";
    std::filesystem::remove(file);
    const town::Plan& plan = plan42();
    const People people(42);
    Director d(plan, file);
    Givers g(people);
    const Mission& m = d.missions()[0];
    g.update(d, plan, m.start + m.facing * 5.0, 0.0f, false, 0.1f);
    REQUIRE(g.count() >= 1);
    CHECK(g.count() <= 4);                                           
    CHECK(g.near(m.start + m.facing * 5.0, 8.0) == m.id);
    CHECK(g.near(d.missions()[1].start, 8.0) == -1);                                   
    CHECK(g.near(m.start + m.facing * 50.0, 8.0) == -1);
    glm::dvec3 feet;
    float yaw = 0.0f;
    REQUIRE(g.where(m.id, feet, yaw));
    CHECK(feet.y > plan.island().ground(m.start));                    
    CHECK(std::sin(yaw) == doctest::Approx(m.facing.x).epsilon(0.01));                    
    std::vector<int> variants;
    std::vector<glm::dvec3> at;
    std::vector<glm::mat4> joints;
    g.draws(variants, at, joints);
    CHECK(variants.empty());                           
                                                                                                 
    CHECK(g.talking() == -1);
    float jaw = 0.0f;
    for (int i = 0; i < 40; ++i) {
        g.update(d, plan, m.start + m.facing * 2.0, 0.0f, false, 0.05f);
        jaw = std::max(jaw, g.jaw());
    }
    CHECK(g.talking() == m.id);
    CHECK(jaw > 0.3f);
    g.draws(variants, at, joints);                     
    CHECK(variants.size() == 1);
    CHECK(joints.size() == std::size_t(people.joints()));
    CHECK(variants[0] == People::giver(0));
    std::uint64_t seed = 0;
    float pitch = 0.0f;
    CHECK(g.voice(seed, pitch));
    CHECK(pitch > 90.0f);
    glm::dvec3 eye, target;
    REQUIRE(g.shot(eye, target));
    CHECK(glm::dot(glm::dvec2(eye.x, eye.z) - m.start, m.facing) > 1.5);
    CHECK(eye.y > feet.y + 1.2);
    g.update(d, plan, m.start + m.facing * 20.0, 8.0f, true, 0.05f);                         
    CHECK(g.talking() == -1);
                                                                                    
    for (int i = 0; i < 20; ++i) g.update(d, plan, m.start + m.facing * 6.0, 3.0f, true, 0.05f);
    CHECK(g.talking() == -1);
    for (int i = 0; i < 20; ++i) g.update(d, plan, m.start + m.facing * 6.0, 0.2f, true, 0.05f);
    CHECK(g.talking() == m.id);
                                                                
    REQUIRE(d.start(m.id,17u));
    g.update(d, plan, m.start, 0.0f, false, 0.1f);
    CHECK(g.talking() == -1);
    CHECK(g.count() == 0);
    std::filesystem::remove(file);
}

TEST_CASE("missions: the next fare is offered to any driver, taxis still collect it automatically") {
    const std::filesystem::path file = std::filesystem::temp_directory_path() / "town_fares_test.sqlite3";
    std::filesystem::remove(file);
    const town::Plan& plan = plan42();
    const People people(plan.seed());
    Director d(plan, file);
    Givers g(people);
    const Mission& f = d.missions()[std::size_t(d.nextFare())];
    g.update(d, plan, f.start, 0.0f, false, 0.1f);
    CHECK(g.near(f.start, 1.0) == -1);                       
    for (int i = 0; i < 20; ++i) g.update(d, plan, f.start + f.facing * 4.0, 0.0f, true, 0.05f, true);
    CHECK(g.near(f.start, 1.0) == f.id);
    CHECK(g.talking() == -1);
    g.update(d, plan, f.start + f.facing * 4.0, 0.0f, true, 0.05f);
    CHECK(g.talking() == f.id);
    CHECK_FALSE(d.start(f.id,{}));
    REQUIRE(d.start(f.id,25u));
    d.update({.at=f.points[0],.vehicle=25u},.01f);
    REQUIRE(d.run());
    CHECK(d.run()->carrying());
    d.update({.at=f.points[1],.vehicle={}},.01f);
    CHECK_FALSE(d.run());
    CHECK(d.outcome().fail==Fail::LeftVehicle);
    std::filesystem::remove(file);
}


TEST_CASE("missions: the trophy cup's profile rises from its plinth to a wide rim") {
    const std::vector<glm::vec2> p = cupProfile();
    REQUIRE(p.size() > 10);
    CHECK(p.front().y == 0.0f);
    CHECK(p.back().y == 1.0f);
    float widest = 0.0f;
    for (std::size_t i = 0; i < p.size(); ++i) {
        CHECK(p[i].x > 0.0f);
        if (i) CHECK(p[i].y >= p[i - 1].y);
        widest = std::max(widest, p[i].x);
    }
    CHECK(p.back().x == widest);                          
}

TEST_CASE("missions: passing all 75 awards the trophy once, kept in the progress file") {
    const std::filesystem::path file = std::filesystem::temp_directory_path() / "town_trophy_test.sqlite3";
    std::filesystem::remove(file);
    const town::Plan& plan = plan42();
    {
        Director d(plan, file);
        for (const Mission& m : d.missions()) {
            CHECK(d.trophyAge() < 0.0f);
            REQUIRE(d.start(m.id,17u));
            for (const glm::dvec2 p : m.points) {
                Status s = statusAt(p);
                d.update(s, 0.1f);
            }
            REQUIRE(d.outcome().state == State::Passed);
        }
        CHECK(d.percent() == doctest::Approx(100.0f));
        CHECK(d.trophyAge() == 0.0f);
        d.update(statusAt({0, 0}), 0.5f);
        CHECK(d.trophyAge() == doctest::Approx(0.5f));
    }
    const Director again(plan, file);                                                                  
    CHECK(again.progress().trophy(plan.island().seed()));
    CHECK(again.trophyAge() < 0.0f);
    std::filesystem::remove(file);
}

TEST_CASE("missions: import once per world without replacing its damaged cells or clock") {
    const auto dir = std::filesystem::temp_directory_path() /
        ("town-progress-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    REQUIRE(std::filesystem::create_directory(dir));
    const auto legacy = dir / "missions.txt";
    const auto first = dir / "seed-42-regional.sqlite3";
    const auto second = dir / "seed-50-regional.sqlite3";
    const std::string text = "42: 2 2 bad 75 4 trophy\n50: 13 74\n";
    std::ofstream(legacy, std::ios::binary) << text;
    const saves::Location where{first,42,99,3};
    saves::Snapshot state;
    state.clock = {371,9.5,26};
    state.cells.emplace_back().damage.coord = {-18,25};
    state.cells.back().damage.showroomGlass = 3;
    REQUIRE(saves::write(where,state,true));
    Progress oldWindow(first);
    Progress player(first,42,legacy);
    CHECK(player.count(42) == 2);
    CHECK(player.trophy(42));
    CHECK(player.count(50) == 0);
    CHECK(std::filesystem::file_size(legacy) == text.size());
    player.pass(42,5);
    oldWindow.pass(42,7);
    oldWindow.inherit(42,player);
    CHECK(oldWindow.passed(42,5));
    CHECK(oldWindow.passed(42,7));
    CHECK(oldWindow.trophy(42));
    REQUIRE(saves::read(where,state) == saves::Result::Loaded);
    REQUIRE(state.cells.size() == 1);
    CHECK(state.cells[0].damage.showroomGlass == 3);
    CHECK(state.clock.steps == 371);
    REQUIRE(saves::write(where,state,true));
    std::ofstream(legacy,std::ios::app) << "42: 11\n";
    Progress restored(first,42,legacy);
    CHECK(restored.trophy(42));
    CHECK(restored.count(42) == 4);
    CHECK(restored.passed(42,7));
    CHECK(restored.passed(42,5));
    CHECK_FALSE(restored.passed(42,11));
    Progress other(second,50,legacy);
    CHECK(other.count(50) == 2);
    CHECK_FALSE(other.trophy(50));
    CHECK(other.count(42) == 0);
    CHECK(Progress(second).passed(50,74));
    CHECK(saves::read({second,50,99,3},state) == saves::Result::Empty);
    CHECK(Progress({},42,legacy).count(42) == 0);
    for (const auto& file : {first,second,legacy}) std::filesystem::remove(file);
    std::filesystem::remove(dir);
}
