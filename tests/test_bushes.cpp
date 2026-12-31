#include "bushes.hpp"
#include "fire.hpp"
#include "gen/ruins.hpp"
#include "renderer_bends.hpp"
#include "gen/cell.hpp"
#include "gen/driveways.hpp"
#include "gen/embankment.hpp"
#include "gen/forest.hpp"
#include "gen/vegetation.hpp"
#include "shared_plan.hpp"

#include <doctest.h>

using namespace phys;

namespace {

                                                                           
Bushes oneBush() {
    Bushes b;
    gen::ColliderPost p;
    p.base = glm::vec3(10.0f, 0.0f, 10.0f);
    p.radius = 0.55f, p.height = 0.9f;
    b.add({0, 0}, {p});
    return b;
}

}              

TEST_CASE("bushes: a car pushes one aside and slows a little once; it springs back") {
    Bushes b = oneBush();
    CHECK(b.count() == 1);
                                                                                       
    traffic::Obstacle car{{9.5f, 0.0f}, {0.0f, 1.0f}, {0.0f, 15.0f}, 2.2f, 0.9f, 0.0f};
    float slowed = 0.0f;
    int hits = 0;
    float most = 0.0f;
    for (int i = 0; i < 90; ++i) {                         
        const std::vector<float> s = b.update({car}, 1.0f / 60.0f);
        slowed += s[0], hits += s[0] > 0.0f;
        std::vector<BushBend> bends;
        b.bends({10.0f, 0.0f, 10.0f}, 8, bends);
        if (!bends.empty()) {
            most = std::max(most, glm::length(bends[0].by));
            CHECK(bends[0].by.x > -0.05f);                                         
            CHECK(glm::length(bends[0].by) <= Bushes::kMaxBend * 0.9f + 1e-4f);
        }
        car.pos += car.vel / 60.0f;
    }
    CHECK(hits == 1);
    CHECK(slowed == doctest::Approx(15.0f * Bushes::kSlow));
    CHECK(most > 0.5f);
                                                                             
    std::vector<BushBend> bends;
    for (int i = 0; i < 600; ++i) b.update({car}, 1.0f / 60.0f);
    b.bends({10.0f, 0.0f, 10.0f}, 8, bends);
    CHECK(bends.empty());
}

TEST_CASE("bushes: a pusher elsewhere, or on another level, leaves it be; the player pushes it too") {
    Bushes b = oneBush();
    const traffic::Obstacle far{{30.0f, 30.0f}, {0.0f, 1.0f}, {0.0f, 10.0f}, 2.2f, 0.9f, 0.0f};
    const traffic::Obstacle above{{10.0f, 10.0f}, {0.0f, 1.0f}, {0.0f, 10.0f}, 2.2f, 0.9f, 6.0f};                 
    for (int i = 0; i < 30; ++i) CHECK(b.update({far, above}, 1.0f / 60.0f) == std::vector<float>{0.0f, 0.0f});
    std::vector<BushBend> bends;
    b.bends({10.0f, 0.0f, 10.0f}, 8, bends);
    CHECK(bends.empty());
                                                                                     
    traffic::Obstacle walker{{10.0f, 8.5f}, {0.0f, 1.0f}, {0.0f, 1.5f}, 0.3f, 0.3f, 0.0f};
    for (int i = 0; i < 60; ++i) {
        CHECK(b.update({walker}, 1.0f / 60.0f)[0] == 0.0f);
        walker.pos += walker.vel / 60.0f;
    }
    b.bends({10.0f, 0.0f, 10.0f}, 8, bends);
    REQUIRE(bends.size() == 1);
    CHECK(bends[0].base.x == doctest::Approx(10.0));
    b.remove({0, 0});
    CHECK(b.count() == 0);
}

TEST_CASE("bushes: dense close leaves fade to one rooted shell with a similar profile") {
    for (auto m : {gen::Model::BushA, gen::Model::BushB, gen::Model::BushC,
                   gen::Model::AzaleaA, gen::Model::AzaleaB}) {
        CAPTURE(int(m));
        CHECK(gen::softPlant(m));
        const auto close = gen::plantMesh(m, 0), mid = gen::plantMesh(m, 1);
        const auto shape = gen::impostorFrame(close), other = gen::impostorFrame(mid);
        MESSAGE("model ", int(m), " triangles ", close.size()/3, " / ", mid.size()/3,
                " radius ", shape.radius, " / ", other.radius, " height ", shape.top, " / ", other.top);
        CHECK(close.size() < 3 * 440);
        REQUIRE(mid.size() == 3 * 20);
        for (const auto& v : mid) CHECK(gen::isCutout(v));
        CHECK(other.bottom < 0.f);
        CHECK(other.top > shape.top * .89f);
        CHECK(other.top < shape.top);
        CHECK(other.radius > shape.radius * .70f);
        CHECK(other.radius < shape.radius * 1.2f);
        CHECK(gen::plantMesh(m, 2).empty());
    }
}

TEST_CASE("bushes: open heath has mixed-height clumps beyond the woodland" * doctest::test_suite("full")) {
    const auto& plan = plan42();
    int cells = 0, shrubs = 0, small = 0, large = 0, clumped = 0;
    for (int j = -20; j <= 20 && cells < 4; ++j) for (int i = -20; i <= 20 && cells < 4; ++i) {
        const auto p = plan.island().mainCentre() + glm::dvec2(i,j) * 1100.;
        const auto y = plan.island().ground(p);
        if (y < 6. || y > 420. || plan.land(p).heath < .6 ||
            plan.metro().district(p) != town::District::Rural || plan.region(p).hood >= 0 ||
            plan.waterReserved(p, 100.) || gen::forestDensity(plan,p) > .08f ||
            town::slopeAt(plan.island(), p) > .25) continue;
        const auto cell = grid::cellAt(p.x,p.y);
        const auto origin = grid::cellOrigin(cell);
        std::vector<gen::Plant> plants;
        gen::addForest(plants,plan,cell,1);
        std::erase_if(plants, [](const auto& t) { return !gen::shrub(t.model); });
        MESSAGE("heath cell (", cell.x, ", ", cell.z, ") ", plants.size(), " shrubs");
        ++cells;
        for (const auto& t : plants) {
            ++shrubs;
            small += t.scale < .8f;
            large += t.scale > 1.5f;
            const auto q = origin + glm::dvec2(t.pos.x,t.pos.z);
            CHECK(grid::cellAt(q.x,q.y) == cell);
            CHECK_FALSE(plan.waterReserved(q));
            CHECK(std::abs(t.pos.y - plan.island().ground(q)) < .02);
            clumped += std::any_of(plants.begin(), plants.end(), [&](const auto& b) {
                return &b != &t && glm::distance(b.pos,t.pos) < 4.f;
            });
        }
    }
    MESSAGE(cells, " cells, ", shrubs, " bushes, ", small, " short, ", large, " tall, ", clumped, " clustered");
    CHECK(cells == 4);
    CHECK(shrubs > cells * 90);
    CHECK(shrubs < cells * 1100);
    CHECK(small > shrubs / 8);
    CHECK(large > 15);
    CHECK(clumped > shrubs / 2);
}

TEST_CASE("bushes: undergrowth leaves a dry, accessible cottage approach" * doctest::test_suite("full")) {
    const auto& plan = plan42();
    REQUIRE(plan.lake());
    const auto lo = plan.lake()->lo-gen::kBankReach, hi = plan.lake()->hi+gen::kBankReach;
    const auto first = grid::cellAt(lo.x,lo.y), last = grid::cellAt(hi.x,hi.y);
    int sites = 0, count = 0;
    for (int z=first.z; z<=last.z && sites<3; ++z) for (int x=first.x; x<=last.x && sites<3; ++x) {
        const grid::CellCoord cell{x,z};
        const auto origin = grid::cellOrigin(cell);
        for (const auto& b : gen::planCell(plan,cell)) {
            if (!b.cottage) continue;
            ++sites;
            const gen::Driveways access(plan, cell, {b});
            const gen::Banks banks(plan, cell, plan.roadsNear(cell, 88.));
            const auto plants = gen::plantCell(plan, cell, 1);
            for (const auto& group : plants.groups) {
                if (!gen::shrub(group.model)) continue;
                for (auto k=group.first; k<group.first+group.count; ++k) {
                    const auto& shrub = plants.data[k];
                    const glm::vec2 local(shrub.pos.x, shrub.pos.z);
                    const auto q = origin + glm::dvec2(local);
                    const auto d = local - b.centre;
                    const glm::vec2 u(glm::dot(d, b.walk.right()), glm::dot(d,b.forward));
                    CHECK_FALSE((glm::all(glm::greaterThan(u,b.footprint.min)) &&
                                 glm::all(glm::lessThan(u,b.footprint.max))));
                    CHECK_FALSE(access.blocked(local, .64f));
                    CHECK_FALSE(banks.covers(q, .64));
                    CHECK_FALSE(plan.waterReserved(q));
                    ++count;
                }
            }
        }
    }
    MESSAGE(sites, " cottage cells, ", count, " shrubs");
    CHECK(sites > 0);
    CHECK(count > 30);
}

TEST_CASE("bushes: country verges leave the highway and its banks clear" * doctest::test_suite("full")) {
    const auto& plan = plan42();
    int sites = 0, verges = 0;
    for (const auto& road : plan.roads().roads) {
        if (sites >= 4) break;
        if (road.hood >= 0 || !road.highwayRoute() || road.slip || road.pts.size()<4) continue;
        const auto p = road.pts[road.pts.size()/2];
        if (plan.island().ground(p) < 5. || plan.region(p).hood >= 0) continue;
        const auto cell = grid::cellAt(p.x,p.y);
        if (!gen::planCell(plan,cell).empty()) continue;
        const auto origin = grid::cellOrigin(cell);
        const gen::Banks banks(plan, cell, plan.roadsNear(cell, 88.));
        const auto plants = gen::plantCell(plan,cell,1);
        ++sites;
        for (const auto& group : plants.groups) {
            if (!gen::shrub(group.model)) continue;
            for (auto k=group.first; k<group.first+group.count; ++k) {
                const auto& shrub = plants.data[k];
                const auto q = origin + glm::dvec2(shrub.pos.x, shrub.pos.z);
                double gap = 1e9;
                for (std::size_t j=1; j<road.pts.size(); ++j)
                    gap = std::min(gap, town::segmentDistance(q,road.pts[j-1],road.pts[j]) - road.halfCorridor());
                CHECK(gap > .4);
                CHECK_FALSE(banks.covers(q, .64));
                verges += gap < 5.;
            }
        }
    }
    MESSAGE(sites, " road cells, ", verges, " bushes within five metres of the edge");
    CHECK(sites == 4);
    CHECK(verges > 0);
}

TEST_CASE("bushes: low plants share vehicle footprints, including reversing across a cell seam") {
    using M=gen::Model;
    for (auto m:{M::BushA,M::AzaleaA,M::PalmettoB,M::GrassB,M::CropHead,M::Reeds,
                 M::WoodGrass,M::Bracken,M::Wildflower,M::Heliconia,M::ElephantEar,M::Bamboo,M::BarrelCactus})
        CHECK(gen::flexible(m));
    for (auto m:{M::Ficus,M::PineA,M::Bench,M::PineLitter,M::Cactus,M::Suv})
        CHECK_FALSE(gen::flexible(m));

    Bushes bushes;
    const traffic::Obstacle reverse{{257,10},{1,0},{-12,0},2.4f,.95f,3};
    const traffic::Obstacle walker{{254,10},{1,0},{2,0},.3f,.3f,3};
    const traffic::Obstacle far{{441,10},{1,0},{10,0},2,.7f,3};
    const auto slow=bushes.update({reverse,walker,far},.02f);
    CHECK(slow==std::vector<float>{0,0,0});
    const auto effects=bushes.visible({256,3,10});
    REQUIRE(effects.vehicles.size()==1);
    vk::DrawUniforms draw;
    for (double x:{0.,256.}) {
        CHECK(vegetation::tracks(draw,effects,{x,0,0},{256,0,0})==1);
        CHECK(draw.uTrackBox[0].value==glm::vec4(-1,0,2.4f,.95f));
        CHECK(glm::vec3(draw.uTrackAt[0].value)==glm::vec3(1,3,10));
        CHECK(draw.uTrackAt[0].value.w==doctest::Approx(5.76));
    }
    CHECK(vegetation::tracks(draw,effects,{512,0,0},{256,0,0})==0);
    bushes.update({},.02f);
    CHECK(bushes.visible({256,3,10}).vehicles.empty());
}

TEST_CASE("bushes: flame and heat consume shrubs without a rigid stump or a hidden collision") {
    const grid::CellCoord cell{0,0};
    for (int i=int(gen::Model::BushA);i<=int(gen::Model::PalmettoB);++i) {
        CAPTURE(i);
        gen::Instances plants;
        plants.groups={{gen::Model(i),0,2}};
        plants.data={{{10,0,10},0,{1,1,1},1.f},{{36,0,10},0,{1,1,1},1.f}};
        const auto roots=gen::fireRoots(plants);
        REQUIRE(roots.size()==2);
        REQUIRE(roots[0].shrub());
        CHECK(gen::treeTrunks(plants).empty());
        fire::Scene fire;
        fire.load(cell,roots);
        fire.flame({5.,.85,10.},{12.,.85,10.},.1);
        REQUIRE(fire.embers().size()==1);
        fire.heat({10.,.32,10.},.3);
        REQUIRE(fire.embers().size()==1);
        fx::Particles particles;
        std::vector<fx::Source> sources;
        fire.update(.5,{9.,1.,10.},particles,sources);
        CHECK_FALSE(sources.empty());
        CHECK_FALSE(fire.changes(cell));
        fire.update(fire::kBushBurn,{9.,1.,10.},particles,sources);
        REQUIRE(fire.embers().empty());
        auto* damage=fire.changes(cell);
        REQUIRE(damage);
        CHECK(damage->trees.empty());
        CHECK(damage->missing(roots[0].base));
        std::vector<Vertex> mesh;
        gen::burntTrees(mesh,plants,*damage,0);
        CHECK(mesh.empty());
        REQUIRE(plants.data.size()==1);
        CHECK(plants.data.front().pos==roots[1].base);
        auto bushes=oneBush();
        bushes.prune(cell,*damage);
        CHECK(bushes.count()==0);
        fire.unload(cell);
        fire.load(cell,roots);
        fire.heat({10.,.32,10.},.3);
        CHECK(fire.embers().empty());
        fire.heat({36.,.32,10.},.3);
        CHECK(fire.embers().size()==1);
    }
}
