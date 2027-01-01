#include "fire.hpp"
#include "gen/ruins.hpp"
#include "mesh.hpp"
#include "play.hpp"
#include "stream_fixture.hpp"
#include "feature_plan.hpp"

#include <doctest.h>
#include <cmath>

namespace {
gen::Placement placement(gen::BuildingType type,std::uint64_t seed=42) {
    gen::Placement p;
    p.type=type;
    p.seed=seed;
    p.lot={{-25,-24},{25,24}};
    p.footprint=gen::footprintOf(p.model());
    p.centre={40,81};
    p.forward={.6f,.8f};
    p.base=12;
    p.footing=11;
    return p;
}

struct Fixture {
    fire::Scene scene;
    fx::Particles fx;
    std::vector<fx::Source> out;
    void update(double dt,glm::dvec3 focus={}) {
        out.clear();
        scene.update(dt,focus,fx,out);
    }
};
}
TEST_CASE("fire: a hit grows from one room, shatters the real panes once, and survives a reload") {
    const grid::CellCoord cell{-4,13};
    const auto p=placement(gen::BuildingType::Victorian);
    auto plan=*gen::interiorPlan(p,grid::cellOrigin(cell));
    const auto hit=plan.world({0,1.9f,plan.floors.front().bounds.max.y});
    Fixture f;
    f.scene.light(p,cell,hit);
    REQUIRE(f.scene.active().size()==1);
    auto first=f.scene.takeUpdates();
    REQUIRE(first.size()==1);
    CHECK(glm::distance(first.front()->buildings.front().hit,plan.local(hit))<.001f);
    CHECK(first.front()->buildings.front().stage==fire::Stage::Ignition);
    f.update(15,hit);
    CHECK(f.scene.state(cell,p.seed)->stage==fire::Stage::Room);
    f.update(44.9,hit);
    CHECK(f.scene.state(cell,p.seed)->stage==fire::Stage::Spread);
    CHECK_FALSE(f.scene.shatter(plan,cell));
    CHECK(f.fx.all().empty());
    f.update(.1,hit);
    CHECK(f.scene.state(cell,p.seed)->stage==fire::Stage::Vented);
    CHECK_FALSE(f.fx.all().empty());
    CHECK(f.scene.shatter(plan,cell));
    CHECK_FALSE(f.scene.shatter(plan,cell));
    CHECK(std::any_of(f.out.begin(),f.out.end(),[](auto& source) {
        return source.smoke>=.95f && source.fire>.7f && glm::length(source.vel)>1.f;
    }));
    f.scene.unload(cell);
    f.scene.load(cell,{});
    CHECK(f.scene.state(cell,p.seed)->stage==fire::Stage::Vented);
    CHECK(first.front()->buildings.front().stage==fire::Stage::Ignition);
    CHECK(f.scene.takeUpdates().size()==1);
    CHECK(f.scene.takeUpdates().empty());
}
TEST_CASE("fire: two hour collapse and a three minute charred house are distinct from blast collapse") {
    bool foundBoth=false,collapsed=false,failed=false;
    for (unsigned seed=0;seed<36 && !foundBoth;++seed) {
        Fixture f;
        const auto p=placement(gen::BuildingType::Victorian,seed);
        const auto hit=glm::dvec3(40,13,81);
        f.scene.light(p,{},hit);
        auto state=[&](){ return *f.scene.state({},p.seed); };
        const auto fall=f.scene.active().front().falls;
        const auto catches=f.scene.active().front().catches;
        f.update(179.99);
        CHECK(state().burning());
        f.update(.01);
        CHECK(state().burning()==catches);
        if (!catches) {
            failed=true;
            CHECK(state().stage==fire::Stage::Scorched);
            CHECK(f.out.empty());
            auto plan=*gen::interiorPlan(p,{});
            CHECK(f.scene.shatter(plan,{}));
        }
        f.update(7019.99);
        CHECK_FALSE(state().ruined());
        f.update(.02);
        CHECK(state().ruined()==fall);
        if (fall) {
            collapsed=true;
            f.update(7200.);
            CHECK(state().stage==fire::Stage::Collapsed);
            CHECK(f.scene.active().empty());
            gen::CellColliders shell;
            gen::ruinBoxes(shell,p,state());
            CHECK(shell.boxes.size()>8);
        } else {
            for (int i=0;i<6;++i) f.scene.light(p,{},hit,true);
            CHECK(state().stage==fire::Stage::Collapsed);
            f.update(3.3);
            auto view=state();
            REQUIRE(view.stage==fire::Stage::Rubble);
            CHECK(f.scene.active().empty());
            gen::CellColliders base;
            gen::ruinBoxes(base,p,view);
            REQUIRE(!base.boxes.empty());
            for (auto& b:base.boxes) CHECK(b.centre.y+b.half.y<p.base+3.1f);
            std::vector<Vertex> one,many;
            MeshBuilder a(one),b(many);
            view.floors=1;
            gen::drawRuin(a,p,view,0);
            view.floors=6;
            gen::drawRuin(b,p,view,0);
            CHECK(one.size()<many.size());
        }
        foundBoth=collapsed && failed;
    }
    CHECK(foundBoth);
}
TEST_CASE("fire: office and industrial ignition remains on the struck floor") {
    for (auto type:{gen::BuildingType::HighRise,gen::BuildingType::Office,gen::BuildingType::Warehouse}) {
        const auto p=placement(type);
        auto plan=*gen::interiorPlan(p,{});
        const auto& floor=plan.floors[plan.floors.size()/2];
        const auto hit=plan.world({floor.bounds.centre().x,floor.base+1.5f,floor.bounds.max.y});
        Fixture f;
        f.scene.light(p,{},hit,true);
        f.update(76.,hit);
        const auto& view=*f.scene.state({},p.seed);
        CHECK_FALSE(view.house);
        CHECK(view.stage==fire::Stage::Vented);
        CHECK(view.affected(plan.local(hit)));
        CHECK_FALSE(view.affected(plan.local(hit)+glm::vec3(18,0,0)));
        int hot=0;
        for (auto& level:plan.floors)
            if (view.affected({view.hit.x,level.base+1.5f,view.hit.z})) ++hot;
        CHECK(hot==1);
        f.update(7200.);
        CHECK(f.scene.state({},p.seed)->stage==fire::Stage::Scorched);
    }
}
TEST_CASE("fire: hot crowns cross a cell seam, summer embers reach three metres and leave solid snags") {
    for (bool summer:{false,true}) {
        int direct=0,slow=0;
        for (unsigned i=1;i<=48;++i) {
            Fixture f;
            f.scene.summer=summer;
            const fire::Trunk tree{{255,2,float(i)},.3f,3};
            f.scene.load({}, {tree});
            f.scene.load({1,0}, {{{.92f,2,float(i)},.3f,3}});
            f.scene.flame({250,6,double(i)},{254.7,6,double(i)});
            REQUIRE(f.scene.embers().size()==1);
            f.update(7);
            direct+=int(f.scene.embers().size()==2);
            f.update(68);
            auto cells=f.scene.takeUpdates();
            REQUIRE(cells.size()==1);
            REQUIRE(cells[0]->trees.size()==1);
            gen::Instances instances;
            instances.data={{tree.base,0,{1,1,1},1},{{255,2,70},0,{1,1,1},1}};
            instances.groups={{gen::Model::PineA,0,2}};
            std::vector<Vertex> mesh;
            gen::burntTrees(mesh,instances,*cells[0],0);
            REQUIRE(instances.data.size()==1);
            CHECK(instances.groups.front().count==1);
            CHECK_FALSE(mesh.empty());
            f.scene.light({{},tree});
            CHECK(f.scene.embers().size()<=2);
            Fixture g;
            g.scene.summer=summer;
            g.scene.load({1,0},{{{1.95f,2,float(i)},.3f,3},{{2.05f,2,float(i)},.3f,3}});
            g.scene.light({{},tree});
            g.update(179.99);
            CHECK(g.scene.embers().size()==1);
            g.update(.01);
            if (g.scene.embers().size()>1) {
                ++slow;
                CHECK(g.scene.embers().back().tree.trunk.base.x<2.f);
            }
        }
        CHECK(direct>=37);
        if (summer) CHECK(slow>=25);
        else CHECK(slow==0);
    }
}

TEST_CASE("fire: old queued meshes cannot replace fresh damage at the same detail level" * doctest::test_suite("full")) {
    const auto& plan=featurePlan42();
    auto source=std::make_shared<stream_test::Content>(1,&plan);
    World world(source,2,false);
    const glm::dvec2 at(128.);
    auto placements=gen::planCell(plan,{});
    REQUIRE(!placements.empty());
    stream_test::until([&]{
        world.update(at,1<<22);
        return world.idle();
    });
    const auto resident=world.residentLod({});
    Fixture f;
    f.scene.light(placements.front(),{},glm::dvec3(128,4,128));
    world.applyDamage(f.scene.takeUpdates());
    world.update(at,0);
    f.update(62.);
    auto latest=f.scene.takeUpdates();
    REQUIRE(!latest.empty());
    world.applyDamage(latest);
    int swaps=0;
    stream_test::until([&]{
        for (auto& m:world.update(at,1<<22).uploads) if (m.cell==grid::CellCoord{}) {
            CHECK(m.damage==latest[0]);
            CHECK(m.lod==resident);
            ++swaps;
        }
        return world.idle();
    });
    CHECK(swaps==1);
}

TEST_CASE("fire: a home loses its roof collider on detonation and stays destroyed after streaming" * doctest::test_suite("full")) {
    const auto& plan=featurePlan42();
    for (const auto& plot:plan.plots()) {
        if (plot.zone!=grid::Zone::Residential) continue;
        const auto cell=grid::cellAt(plot.centre.x,plot.centre.y);
        for (const auto& b:gen::planCell(plan,cell)) {
            if (b.type!=gen::BuildingType::Victorian) continue;
            const auto context=gen::interiorPlan(b,grid::cellOrigin(cell));
            if (!context) continue;
            const auto front=context->world(context->door+glm::vec3(0,0,1.25f));
            const auto mid=context->floors.front().bounds.centre();
            const auto centre=context->world({mid.x,0.f,mid.y});
            Play play(plan,nullptr);
            Camera camera;
            auto advance=[&](){ play.update({},{},1.f/60.f,camera); };
            auto move=[&](glm::dvec2 at){
                play.spawn(at,0);
                advance();
                stream_test::until([&] { advance(); return play.settled(); });
            };
            const auto height=[&]{
                return play.world().groundBelow(centre.x,centre.z,b.base+25.f,b.base-1.f)-b.base;
            };
            move({front.x,front.z});
            CHECK(height()>2.f);
            for (int i=0;i<6;++i) play.fires().light(b,cell,centre,true);
            advance();
            CHECK(height()<1.2f);
            play.stageFire(3.3,centre); advance();
            const auto peak=height(); CHECK(peak>1.);
            move({front.x+1800.,front.z});
            move({front.x,front.z});
            CHECK(height()==doctest::Approx(peak).epsilon(.02));
            return;
        }
    }
    FAIL("No residential building in reference plan");
}

TEST_CASE("fire: a gap of two metres between crowns can carry fire but a cliff blocks it") {
    int lit=0;
    for (int i=0;i<40;++i) {
        Fixture f;
        f.scene.load({},{{{18,3,float(i)},.4f,4,3,11},{{10,24,float(i)},.4f,4,3,11}});
        f.scene.light({{},{{10,3,float(i)},.4f,4,3,11}});
        f.update(8.);
        for (auto& fire:f.scene.embers()) {
            CHECK(fire.tree.trunk.base.y==3.f);
            if (fire.tree.trunk.base.x==18.f) ++lit;
        }
    }
    CHECK(lit>=32);
}

TEST_CASE("fire: only garden sheds can cook off and only once, including while streamed out") {
    int sheds=0, bottles=0;
    for (unsigned seed=1;seed<=160;++seed) {
        const auto p=placement(gen::BuildingType::Shed,seed);
        const auto b=fire::ignite(p,{0,0},{},0.,false);
        if (p.model().shed.garage) { CHECK(b.bottleDelay==0.); continue; }
        ++sheds;
        if (!b.bottleDelay) continue;
        ++bottles;
        if (bottles>2) continue;
        Fixture f;
        const grid::CellCoord c{42,53};
        f.scene.light(p,c,b.origin);
        f.update(39.);
        CHECK(f.scene.takeBottleBlasts().empty());
        f.update(65.);
        auto hits=f.scene.takeBottleBlasts();
        REQUIRE(hits.size()==1);
        CHECK(f.scene.state(c,p.seed)->stage==fire::Stage::Rubble);
        CHECK(f.scene.active().empty());
        f.scene.light(p,c,hits.front());
        f.update(300.);
        CHECK(f.scene.takeBottleBlasts().empty());
    }
    CHECK(bottles>sheds*.35);
    CHECK(bottles<sheds*.65);
}

TEST_CASE("fire: a burning gas shed triggers a single audible blast and permanent rubble") {
    Play play(featurePlan42(),nullptr);
    const grid::CellCoord cell{0,0};
    for (unsigned seed=1;seed<100;++seed) {
        const auto p=placement(gen::BuildingType::Shed,seed);
        auto b=fire::ignite(p,cell,{},0.,false);
        if (!b.bottleDelay) continue;
        play.fires().light(p,cell,b.world(b.bottle));
        play.stageFire(30.,b.origin);
        CHECK(play.detonations().empty());
        play.stageFire(71.,b.origin);
        REQUIRE(play.detonations().size()==1);
        CHECK(glm::distance(play.detonations().front().at,b.world(b.bottle))<.01);
        CHECK(play.fires().state(cell,seed)->stage==fire::Stage::Rubble);
        play.stageFire(120.,b.origin);
        CHECK(play.detonations().size()==1);
        return;
    }
    FAIL("no bottle among garden sheds");
}

TEST_CASE("fire: a stream can light a second wall and the floor above without resetting the first room") {
    const grid::CellCoord cell{-4,13};
    const auto p=placement(gen::BuildingType::Victorian);
    auto plan=*gen::interiorPlan(p,grid::cellOrigin(cell));
    REQUIRE(plan.floors.size()>=2);
    const auto& base=plan.floors[0];
    const auto& upper=plan.floors[1];
    const glm::vec3 a(0,base.base+1.6f,base.bounds.max.y);
    const glm::vec3 b(0,upper.base+1.6f,upper.bounds.max.y);
    const glm::vec3 c(0,a.y,base.bounds.min.y);
    Fixture f;
    const auto state=[&]() -> const auto& {return *f.scene.state(cell,p.seed);};
    f.scene.light(p,cell,plan.world(a));
    CHECK_FALSE(state().affected(b));
    CHECK_FALSE(state().affected(c));
    f.update(12.,plan.world(a));
    auto previous=f.scene.takeUpdates();
    for (auto at:{b,c}) for (int i=0;i<20;++i) f.scene.light(p,cell,plan.world(at));
    CHECK(f.scene.revision()==3);
    CHECK(f.scene.active().size()==3);
    CHECK_FALSE(previous.front()->find(p.seed)->affected(b));
    REQUIRE(state().affected(a));
    REQUIRE(state().affected(b));
    REQUIRE(state().affected(c));
    f.update(4.,plan.world(a));
    CHECK(state().area(a)->stage==fire::Stage::Room);
    CHECK(state().area(b)->stage==fire::Stage::Ignition);
    for (auto at:{a,b,c}) CHECK(std::any_of(f.out.begin(),f.out.end(),[&](const auto& source) {
        return source.fire>0 && glm::distance(source.at,plan.world(at))<.1;
    }));
    f.update(45.,plan.world(a));
    CHECK(state().stage==fire::Stage::Vented);
    CHECK(state().extra.front().stage==fire::Stage::Spread);
    f.scene.light(p,cell,plan.world(a),true);
    CHECK(state().ruined());
    CHECK(state().extra.empty());
    CHECK(f.scene.active().size()==1);
}

TEST_CASE("fire: a vented office keeps a smoky burning interior on its affected floor") {
    const auto p=placement(gen::BuildingType::Office);
    const auto plan=*gen::interiorPlan(p,{});
    const auto& level=plan.floors.front();
    const auto c=level.bounds.centre();
    const auto at=plan.world({c.x,level.base+1.4f,c.y});
    Fixture f;
    f.scene.light(p,{},at);
    f.update(61.,at);
    std::vector<fx::Source> indoor;
    for (const auto& source:f.out) if (source.ceiling!=0.) {
        const auto q=plan.local(source.at);
        CHECK(q.y>level.base);
        CHECK(q.y<level.top);
        CHECK(source.smoke>.5f);
        CHECK(source.fire>.6f);
        CHECK(f.scene.state({},p.seed)->affected(q));
        indoor.push_back(source);
    }
    REQUIRE(indoor.size()>=4);
    CHECK(indoor.size()<=12);
    fx::Particles cloud;
    for (int i=0;i<180;++i) cloud.update(indoor,{12,5},1.f/60.f);
    int smoke=0,flames=0;
    for (const auto& particle:cloud.all()) {
        CHECK(particle.pos.y<=p.base+level.top);
        smoke+=particle.kind==fx::Kind::Smoke;
        flames+=particle.kind==fx::Kind::Fire;
    }
    CHECK(smoke>50);
    CHECK(flames>50);
    f.update(180.,at);
    CHECK(f.out.empty());
}
#include "fire_duration.hpp"
