#include "aircraft.hpp"
#include "fire.hpp"
#include "play_cell.hpp"
#include "shared_plan.hpp"
#include <doctest.h>

namespace {
using C=gen::Craft;
constexpr float tick=phys::World::kStep;

TEST_CASE("flamethrower lights the outer foliage of each tree model and leaves heat spread unchanged") {
    for (int i=0;i<gen::kFirstBush;++i) {
        CAPTURE(i);
        const auto model=gen::Model(i);
        gen::Instances plants;
        plants.groups={{model,0,1}};
        plants.data={{{2,0,40},0,{1,1,1},1.f}};
        const auto trees=gen::treeTrunks(plants);
        REQUIRE(trees.size()==1);
        const grid::CellCoord cell{1,0};
        const auto root=fire::Tree{cell,trees.front()}.at();
        glm::vec3 leaf{};
        const auto radius=[](glm::vec3 v){return std::hypot(v.x,v.z);};
        for (const auto& v:gen::plantMesh(model,0))
            if (v.material==std::uint32_t(Material::Leaves) && radius(v.pos)>radius(leaf)) leaf=v.pos;
        REQUIRE(radius(leaf)>trees[0].crown+.8f);
        const auto target=root+glm::dvec3(leaf);
        const auto tangent=glm::normalize(glm::dvec3(leaf.z,0,-leaf.x));
        const auto from=target-tangent*14.;
        fire::Scene forest;
        forest.load(cell,trees);
        forest.heat(target,.8);
        CHECK(forest.embers().empty());
        forest.flame(from,target+tangent);
        REQUIRE(forest.embers().size()==1);
        std::vector<fx::Source> sources(26);
        fx::Particles particles;
        forest.update(.3,from,particles,sources);
        REQUIRE(sources.size()==29);
        CHECK(std::count_if(sources.begin()+26,sources.end(),[&](const auto& source){
            return source.fire>1.f && glm::distance(source.at,target)<.1;
        })==1);
        CHECK(std::count_if(sources.begin()+26,sources.end(),[&](const auto& source){
            return source.fire>0.f && glm::distance(source.at,root)<1.;
        })==2);
        particles.update(sources,{},.06f);
        CHECK(std::any_of(particles.all().begin(),particles.all().end(),[&](const auto& p){
            return p.kind==fx::Kind::Fire && glm::distance(p.pos,target)<.8;
        }));
        forest.flame(from,target+tangent);
        REQUIRE(forest.embers().size()==1);
        CHECK(forest.embers().front().start==0.);
        sources.clear();
        forest.update(fire::kSnagAge,from,particles,sources);
        REQUIRE(forest.changes(cell));
        CHECK(forest.changes(cell)->trees.size()==1);
    }
}

TEST_CASE("flamethrower widening catches a distant trunk across a seam but stops at a wall") {
    const grid::CellCoord cell{1,0};
    const fire::Trunk near{{-8,0,1.5f},.3f,6.f,1.f,12.f};
    const fire::Trunk far{{3,0,1.5f},.3f,6.f,1.f,12.f};
    fire::Scene forest;
    forest.load(cell,{near,far});
    forest.flame({244,1.4,0},{258,1.4,0});
    CHECK(forest.embers().empty());
    forest.flame({244,1.4,0},{262,1.4,0});
    REQUIRE(forest.embers().size()==1);
    CHECK(forest.embers().front().tree.trunk.base==far.base);
    fire::Scene upward;
    upward.load(cell,{far});
    upward.flame({259,1.4,3.3},{259,17.,3.3});
    REQUIRE(upward.embers().size()==1);
}

TEST_CASE("flamethrower contact at a solid stem lights the bark on the shooter side") {
    gen::CellColliders col;
    col.cell={1,0};
    const fire::Trunk stem{{4,0,6},.72f,7.f,3.f,21.f};
    col.posts.push_back({stem.base,stem.radius,stem.tip()+.2f});
    phys::World world;
    world.addStatic(col);
    const glm::vec3 from(248,1.4,6);
    JPH::BodyID id;
    glm::vec3 point;
    REQUIRE(world.castRay(from,{1,0,0},18.f,id,point));
    fire::Scene forest;
    forest.load(col.cell,{stem});
    forest.flame(from,point);
    REQUIRE(forest.embers().size()==1);
    std::vector<fx::Source> sources;
    fx::Particles particles;
    forest.update(.5,from,particles,sources);
    CHECK(std::any_of(sources.begin(),sources.end(),[&](const auto& s){
        return s.fire>1.f && glm::distance(s.at,glm::dvec3(point))<.04;
    }));
}

TEST_CASE("tree collision posts reach the crown tips of the generated trees") {
    const auto& plan=plan42();
    int count=0;
    for (const grid::CellCoord c : {grid::CellCoord{-7,-4}, {-6,-4}, {-7,-3}}) {
        const auto col=gen::cellColliders(plan,c);
        for (const auto& t:col.trees) {
            const auto post=std::find_if(col.posts.begin(),col.posts.end(),[&](const auto& p){return p.base==t.base;});
            REQUIRE(post!=col.posts.end());
            CHECK(post->height-.2f==doctest::Approx(t.tip()));
            CHECK(post->radius==t.radius);
            ++count;
        }
    }
    CHECK(count>0);
}

TEST_CASE("stripped crowns stop obstructing wings and rotors while the remaining trunk stays solid") {
    const grid::CellCoord cell{1,0};
    const fire::Trunk tree{{1.94f,0,110.2f},.25f,3.f,.4f,18.f};
    fire::Scene forest;
    forest.load(cell,{tree});
    forest.scorch(cell,{{13.94f,0,110.2f},{},20,true,true},true);
    const auto* damage=forest.changes(cell);
    REQUIRE(damage);
    REQUIRE(damage->trees.size()==1);
    PlayCell loaded{};
    loaded.posts.push_back({tree.base,tree.radius,tree.tip()+.2f});
    std::vector<gen::ColliderPost> posts;
    loaded.survivingPosts(*damage,posts);
    REQUIRE(posts.size()==1);
    CHECK(posts.front().height==doctest::Approx(3.2f));
    terrain::Island land(42);
    land.setGroundProfile([](std::uint64_t,glm::dvec2){return 0.;});
    phys::World w;
    phys::Aircraft heli(w,C::Heli,land,{253,10,110},0.f);
    heli.teleport({253,10,110});
    heli.fly({.piloted=true},tick);
    w.step();
    heli.afterStep(&forest);
    CHECK_FALSE(heli.crashed());
    CHECK(heli.throttle()==1.f);
}

TEST_CASE("a fast outer wing strike breaks the aircraft even when most of the impulse becomes yaw") {
    terrain::Island land(42);
    for (auto type : {C::Ultralight,C::Cessna,C::Jet,C::Fighter,C::Widebody})
    for (float side : {-1.f,1.f}) for (bool nearMiss : {false,true}) {
        CAPTURE(type); CAPTURE(side); CAPTURE(nearMiss);
        phys::World w;
        phys::Aircraft plane(w,type,land,{128,2000,110},0.f);
        plane.teleport({128,2000,110});
        const auto s=plane.spec();
        gen::CellColliders col;
        col.cell={0,0};
        const float dx=s.wingHalf.x+(nearMiss ? .8f : -.1f);
        col.posts.push_back({{128.f+side*dx,2000.f+s.wingCentre.y-12.f,119.f},.3f,12.4f});
        w.addStatic(col);
        float speed=0;
        for (int i=0;i<80 && !plane.crashed() && plane.position().z<143;++i) {
            plane.fly({.piloted=true},tick);
            w.step();
            speed=std::max(speed,w.postStrike(plane.id()));
            plane.afterStep();
        }
        CAPTURE(speed);
        CHECK(plane.crashed()!=nearMiss);
        if (!nearMiss) {
            CHECK(speed>phys::Aircraft::kCrashStop);
            CHECK(std::abs(w.bodies().GetAngularVelocity(plane.id()).GetY())>.01f);
        } else CHECK(speed==0.f);
    }
}

TEST_CASE("rotor tips hit solid trunks across a cell seam but clear an adjacent pole") {
    terrain::Island land(42);
    land.setGroundProfile([](std::uint64_t,glm::dvec2){return 0.;});
    for (auto c : {C::Heli,C::AttackHeli}) for (float reach : {4.94f,5.75f}) {
        CAPTURE(c); CAPTURE(reach);
        phys::World w;
        phys::Aircraft heli(w,c,land,{253,10,110},0.f);
        heli.teleport({253,10,110});
        fire::Scene forest;
        forest.load({1,0},{{{reach-3.f,0.f,110.2f},.25f,3.f,.4f,15.f}});
        heli.fly({.piloted=true},tick);
        w.step();
        heli.afterStep(&forest);
        CHECK(heli.crashed()==(reach<5.f));
        CHECK(heli.throttle()==(reach<5.f ? 0.f : 1.f));
    }
}

TEST_CASE("foliage slows the spinning disc and costs lift until the blades clear") {
    terrain::Island land(42);
    land.setGroundProfile([](std::uint64_t,glm::dvec2){return 0.;});
    for (auto c : {C::Heli,C::AttackHeli}) {
        phys::World w;
        phys::Aircraft a(w,c,land,{253,10,110},0.f);
        a.teleport({253,10,110});
        fire::Scene trees;
        const auto step=[&] {
            a.fly({.piloted=true},tick);
            w.step();
            a.afterStep(&trees);
        };
        trees.load({1,0},{{{3.f,0.f,110.2f},.28f,4.f,2.4f,17.f}});
        for (int i=0;i<6;++i) step();
        const float brushed=a.throttle();
        CHECK(brushed<.98f);
        CHECK(brushed>.78f);
        for (int i=0;i<36;++i) step();
        CHECK(a.throttle()<brushed-.2f);
        CHECK(a.velocity().y<-1.f);
        CHECK_FALSE(a.crashed());
        trees.unload({1,0});
        for (int i=0;i<150;++i) step();
        CHECK(a.throttle()==1.f);
        CHECK_FALSE(a.crashed());
    }
}
}

TEST_CASE("a rising flame brushes the tip of a low crown but misses a higher pass") {
    fire::Scene forest;
    forest.load({0,0},{{{13,0,10},.15f,.5f,.5f,2.f}});
    forest.flame({0,1.65,10},{16,4.296,10});
    CHECK(forest.embers().empty());
    forest.flame({0,.65,10},{16,3.296,10});
    REQUIRE(forest.embers().size()==1);
    CHECK(forest.embers().front().contact.y==2.f);
}
