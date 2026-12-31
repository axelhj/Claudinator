#include "stream_fixture.hpp"
#include "world.hpp"
#include "facade_fire.hpp"

#include <doctest.h>
#include <cstring>

namespace {

fire::Snapshot strike(grid::CellCoord cell, fire::Stage stage) {
    auto state = std::make_shared<fire::Cell>();
    state->coord = cell;
    fire::Structure hit;
    hit.seed = 13;
    hit.stage = stage;
    state->buildings.push_back(hit);
    state->marks.push_back({{15, 2, 31}, {}, 12, true});
    state->trees.push_back({{33, 2, 36}, .25f, 4.f});
    return state;
}

}

TEST_CASE("damage replay records only changes, retains the prior state and seeks in both directions") {
    world::DamageHistory<fire::Snapshot, CellMesh> tape(1024);
    const auto old = strike({}, fire::Stage::Room);
    const auto vented = strike({}, fire::Stage::Vented);
    const auto rubble = strike({}, fire::Stage::Rubble);
    const auto other = strike({1, 0}, fire::Stage::Collapsed);
    tape.set(0, old);
    tape.record(10.);
    tape.set(0, vented);
    tape.record(11.);
    tape.set(1, other);
    tape.record(12.);
    tape.set(0, rubble);
    tape.record(26.);
    int calls = 0;
    const auto changed = [&](auto) { ++calls; };
    tape.seek(10.99, changed);
    CHECK(tape.get(0) == vented);
    CHECK_FALSE(tape.get(1));
    CHECK(calls == 2);
    tape.seek(10.5, changed);
    CHECK(calls == 2);
    tape.seek(11., changed);
    CHECK(tape.get(1) == other);
    CHECK(calls == 3);
    tape.seek(12., changed);
    CHECK(tape.get(0) == rubble);
    CHECK_FALSE(tape.replaying());
    tape.record(30.);
    tape.seek(10., changed);
    CHECK(tape.get(0) == rubble);
    CHECK(tape.get(1) == other);
    CHECK(calls == 4);
}

TEST_CASE("damage replay coalesces a long seek and bounds the version cache") {
    const auto initial = strike({}, fire::Stage::Room);
    const auto burnt = strike({}, fire::Stage::Scorched);
    const auto ruins = strike({}, fire::Stage::Rubble);
    CellMesh mesh{{}, 2, {}, {}};
    mesh.mesh.vertices.resize(3);
    world::DamageHistory<fire::Snapshot, CellMesh> tape(mesh.bytes());
    tape.set(0, initial);
    tape.remember(0, 2, initial, mesh);
    CHECK_FALSE(tape.cached(0, 2, initial));
    tape.record(1.);
    tape.set(0, burnt);
    tape.record(2.);
    tape.set(0, ruins);
    tape.remember(0, 2, burnt, mesh);
    REQUIRE(tape.cached(0, 2, burnt));
    tape.remember(0, 2, ruins, mesh);
    CHECK_FALSE(tape.cached(0, 2, burnt));
    CHECK_FALSE(tape.cached(0, 1, ruins));
    CHECK(tape.cached(0, 2, ruins));
    int calls = 0;
    tape.seek(0., [&](auto) { ++calls; });
    CHECK(calls == 1);
    CHECK(tape.get(0) == initial);
    tape.clear();
    CHECK(tape.get(0) == ruins);
    CHECK_FALSE(tape.cached(0, 2, ruins));
}

TEST_CASE("damage rebuilds start with intact plants across strikes and detail changes") {
    const auto& plan=plan42();
    World world(std::make_shared<stream_test::Content>(1),2,false);
    const auto verify=[&](int lod,double x,bool scorch) {
        auto damage=std::make_shared<fire::Cell>();
        if (scorch) damage->marks.push_back({{128,0,128},{},200,true,true});
        world.applyDamage({damage});
        const auto fresh=damagedCell(plan,{},lod,damage);
        stream_test::until([&]{
            const auto update=world.update({x,128.},32u<<20);
            for (const auto& m:update.uploads) if (m.cell==grid::CellCoord{}) {
                REQUIRE(m.damage==damage);
                REQUIRE(m.lod==lod);
                CHECK(m.plants.scorches==unsigned(scorch));
                const auto& expected=fresh.plants.data;
                REQUIRE_FALSE(expected.empty());
                REQUIRE(m.plants.data.size()==expected.size());
                CHECK(std::memcmp(m.plants.data.data(),expected.data(),fresh.plants.bytes())==0);
                return true;
            }
            return false;
        });
    };
    verify(1,810.,true);
    verify(1,810.,false);
    verify(0,128.,false);
    verify(0,128.,true);
}

TEST_CASE("damage replay restores live cells immediately and rejects obsolete queued uploads") {
    (void)plan42(); // Warm the shared plan before starting the streaming timeout.
    auto source = std::make_shared<stream_test::Content>(1);
    source->realOrigin = true;
    World world(source, 2, false);
    const glm::dvec2 camera{1600., 128.};
    const auto live = strike({}, fire::Stage::Rubble);
    const auto settle = [&](fire::Snapshot expected) {
        int count = 0;
        stream_test::until([&] {
            const auto update = world.update(camera, 8u << 20);
            REQUIRE(update.uploads.size() <= 4);
            for (const auto& m : update.uploads) {
                if (m.cell != grid::CellCoord{}) continue;
                CHECK(m.damage == expected);
                if (expected==live) CHECK(m.replaySwap);
                CHECK(m.plants.scorches == (expected ? 1u : 0u));
                CHECK(m.lod == 2);
                ++count;
            }
            return world.idle();
        });
        return count;
    };
    REQUIRE(settle({}) == 1);
    world.recordDamageAt(0.);
    world.recordDamageAt(2.);
    world.applyDamage({live});
    REQUIRE(settle(live) == 1);
    world.showDamageAt(1.);
    REQUIRE(settle({}) == 1);
    world.showDamageAt(1.9);
    CHECK(settle({}) == 0);
    world.endDamageReplay();
    const auto restored = world.update(camera, 8u << 20);
    REQUIRE(restored.uploads.size() == 1);
    CHECK(restored.uploads.front().damage == live);
    CHECK(restored.uploads.front().replaySwap);
    world.showDamageAt(1.);
    world.update(camera, 0);
    world.showDamageAt(2.);
    CHECK(settle(live) == 0);
    world.showDamageAt(0.);
    REQUIRE(settle({}) == 1);
    world.clearDamageHistory();
    CHECK(settle(live) == 1);
    world.showDamageAt(0.);
    CHECK(settle(live) == 0);
}

TEST_CASE("damage replay restores a shared skyline tile through the clean version" * doctest::test_suite("full")) {
    (void)plan42();
    World world(std::make_shared<stream_test::Content>(8), 2);
    const world::FarTile centre{0, 0, 0};
    const auto settle = [&](std::size_t count, bool changed) {
        int replacements = 0;
        stream_test::until([&] {
            const auto update = world.update({128, 128}, 32u << 20, false, 5000.);
            for (const auto& tile : update.farEvictions) CHECK_FALSE(tile == centre);
            for (const auto& mesh : update.farUploads) {
                if (mesh.tile != centre) continue;
                CHECK(mesh.changed == changed);
                if (count) {
                    REQUIRE(mesh.ruins);
                    CHECK(mesh.ruins->size() == count);
                    CHECK(mesh.ruins->contains(grid::key({})));
                } else CHECK_FALSE(mesh.ruins);
                ++replacements;
            }
            return world.idle();
        });
        CHECK(replacements == 1);
    };
    settle(0, false);
    world.recordDamageAt(1.);
    world.applyDamage({strike({}, fire::Stage::Collapsed)});
    world.recordDamageAt(2.);
    world.applyDamage({strike({1, 0}, fire::Stage::Rubble)});
    settle(2, true);
    world.showDamageAt(1.5);
    settle(1, true);
    world.showDamageAt(0.);
    settle(0, true);
    world.endDamageReplay();
    settle(2, true);
}

TEST_CASE("a fresh blast hides the old pane immediately, independently of room heat") {
    gen::Placement p;
    p.type=gen::BuildingType::Office;
    p.seed=42;
    p.lot={{-25,-24},{25,24}};
    p.footprint=gen::footprintOf(p.model());
    p.centre={40,81};
    p.forward={.6f,.8f};
    p.base=12;
    p.footing=11;
    const grid::CellCoord cell{-8001,7012};
    const auto origin=grid::cellOrigin(cell);
    const auto plan=gen::interiorPlan(p,origin);
    REQUIRE(plan);
    const auto& floor=plan->floors.front();
    const auto hit=plan->world({floor.bounds.centre().x,1.4f,floor.bounds.max.y});
    fire::Scene scene;
    scene.light(p,cell,hit,true,4.f,fire::Payload::Missile);
    std::vector<fire::FacadeLight> panes;
    fire::facadeLights(panes,scene,hit);
    REQUIRE(panes.size()>=2);
    CHECK(panes.front().radius<0.f);
    CHECK(panes.back().age<0.f);
    fire::FacadeBlock block;
    block.pack(panes,hit);
    CHECK(glm::length(glm::vec3(block.patches.front().centre))<.01f);
    CHECK(block.patches.front().bounds.y==doctest::Approx(p.base+floor.top));
    fx::Particles particles;
    std::vector<fx::Source> sources;
    scene.update(fire::kExteriorBurn+8.,hit,particles,sources);
    fire::facadeLights(panes,scene,hit);
    REQUIRE_FALSE(panes.empty());
    CHECK(panes.front().age==doctest::Approx(8.));
    CHECK(panes.front().radius>0.f);
    fire::facadeLights(panes,scene,hit+glm::dvec3(5000,0,0));
    CHECK(panes.empty());
}
