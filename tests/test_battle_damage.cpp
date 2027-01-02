#include "fire.hpp"
#include "gen/ruins.hpp"
#include "gen/vegetation.hpp"
#include "play.hpp"
#include "stream_fixture.hpp"

#include <doctest.h>

namespace {

gen::Placement target(gen::BuildingType type) {
    gen::Placement p;
    p.type=type;
    p.seed=42;
    p.lot={{-25,-24},{25,24}};
    p.footprint=gen::footprintOf(p.model());
    p.centre={4,81};
    p.forward={.6f,.8f};
    p.base=12;
    p.footing=11;
    return p;
}

}

TEST_CASE("battle damage: direct bombs breach frames and collapse houses, misses and smaller charges start fires") {
    const grid::CellCoord c{91,-35};
    for (auto type:{gen::BuildingType::Office,gen::BuildingType::HighRise,
                    gen::BuildingType::Warehouse,gen::BuildingType::Victorian}) {
        const auto p=target(type);
        const auto box=gen::buildingBoxes(p).front();
        const auto centre=grid::cellOrigin(c)+glm::dvec2(box.centre.x,box.centre.z);
        const auto away=glm::dvec2(box.forward.y,-box.forward.x);
        fire::Scene fires;
        fires.impact(p,c,centre+away*150.,14.f,true);
        CHECK_FALSE(fires.state(c,p.seed));
        fires.impact(p,c,centre,7.5f,false);
        REQUIRE(fires.state(c,p.seed));
        CHECK(fires.state(c,p.seed)->burning());
        REQUIRE(fires.active().size()==1);
        fires.impact(p,c,centre,14.f,true);
        const auto& damage=*fires.state(c,p.seed);
        if (type==gen::BuildingType::Victorian) CHECK(damage.stage==fire::Stage::Collapsed);
        else {
            CHECK(damage.steel);
            CHECK_FALSE(damage.ruined());
            CHECK(damage.breaches.size()==1);
        }
        auto revision=fires.revision();
        fires.impact(p,c,centre,14.f,true);
        fires.impact(p,c,centre,7.5f,false);
        if (type==gen::BuildingType::Victorian) {
            CHECK(fires.revision()==revision+1);
            CHECK(fires.state(c,p.seed)->damage.impactJ==2*fire::kAircraftBombJ);
        } else CHECK(fires.revision()==revision);
    }
    const auto office=target(gen::BuildingType::Office);
    const auto edge=office.footprint.max.x;
    const auto right=glm::vec2(office.forward.y,-office.forward.x);
    const auto hit=grid::cellOrigin(c)+glm::dvec2(office.centre+(edge+2.f)*right+
                                                office.footprint.centre().y*office.forward);
    fire::Scene nearby;
    nearby.impact(office,c,hit,14.f,true);
    REQUIRE(nearby.state(c,office.seed));
    CHECK(nearby.state(c,office.seed)->burning());
}

TEST_CASE("battle damage: the blast core removes living and burned trees while the perimeter burns") {
    fire::Scene scene;
    const fire::Trunk near{{1,2,17},.3f,3,2,11},edge{{9,2,17},.3f,3,2,11},far{{20,2,17},.3f,3,2,11};
    const grid::CellCoord c{1,0};
    const fire::Scorch across{{-1,2,17},{},14,false};
    const fire::Scorch owner{{255,2,17},{},14,true};
    scene.load(c,{near,edge,far});
    scene.scorch(c,across,false);
    CHECK(scene.embers().size()==2);
    REQUIRE(scene.changes(c));
    CHECK(scene.changes(c)->uprooted.empty());
    scene.scorch({},owner,true);
    scene.scorch(c,across,true);
    REQUIRE(scene.embers().size()==1);
    CHECK(scene.embers().front().tree.trunk.base==edge.base);
    scene.light({c,near});
    CHECK(scene.embers().size()==1);
    scene.scorch(c,across,true);
    const auto& damage=*scene.changes(c);
    REQUIRE(damage.uprooted.size()==1);
    CHECK(damage.missing(near.base));
    CHECK(damage.marks.size()==1);
    gen::Instances plants;
    for (const auto& t:{near,edge,far,near,far}) plants.data.push_back({t.base,0,{1,1,1},1});
    plants.groups={{gen::Model::PineA,0,3},{gen::Model::GrassA,3,2}};
    std::vector<Vertex> mesh;
    gen::burntTrees(mesh,plants,damage,0);
    REQUIRE(plants.data.size()==3);
    CHECK(plants.data.front().pos==edge.base);
    CHECK(plants.groups.front().count==2);
    CHECK(plants.groups.back().first==2);
    CHECK(plants.scorches==0);
    gen::Instances empty;
    gen::burntTrees(mesh,empty,*scene.changes({}),1);
    REQUIRE(empty.scorches==1);
    REQUIRE(empty.data.size()==1);
    CHECK(empty.data.front().scale==14);
    CHECK(empty.data.front().pos==owner.centre);

    fx::Particles fx;
    std::vector<fx::Source> out;
    scene.update(76.,{},fx,out);
    CHECK(damage.trees.size()==1);
    scene.scorch(c,{{9,2,17},{},14,true},true);
    CHECK(damage.trees.empty());
    CHECK(damage.missing(edge.base));
    CHECK_FALSE(damage.missing(far.base));
}

TEST_CASE("battle damage: a blasted tree loses its solid post and remains missing on reload" * doctest::test_suite("full")) {
    const auto& plan=plan42();
    Play play(plan,nullptr);
    Camera camera;
    const auto move=[&](glm::dvec2 at) {
        play.spawn(at,0);
        play.update({},{},1.f/60.f,camera);
        stream_test::until([&]{
            play.update({},{},1.f/60.f,camera);
            return play.settled();
        });
    };
    for (int i=0;i<8;++i) {
        const grid::CellCoord cell{i,0};
        auto roots=gen::treeTrunks(gen::plantCell(plan,cell,1));
        for (const auto& tree:roots) {
            if (tree.height<2.f || tree.base.x<30.f || tree.base.x>210.f ||
                tree.base.z<30.f || tree.base.z>226.f) continue;
            const auto at=grid::cellOrigin(cell)+glm::dvec2(tree.base.x,tree.base.z);
            const auto nearby=at+glm::dvec2(29,0);
            move(nearby);
            const auto top=[&] {
                return play.world().groundBelow(at.x,at.y,tree.base.y+tree.height+1.f,tree.base.y-2.f)-tree.base.y;
            };
            REQUIRE(top()>1.5f);
            play.battleImpact(at,true,true);
            REQUIRE(play.fires().changes(cell));
            CHECK(play.fires().changes(cell)->missing(tree.base));
            CHECK(top()<1.f);
            move(at+glm::dvec2(1800,0));
            move(nearby);
            CHECK(top()<1.f);
            return;
        }
    }
    FAIL("No mature reference tree");
}

TEST_CASE("battle damage: strikes outside the loaded ring persist for cell generation" * doctest::test_suite("full")) {
    const auto& plan=plan42();
    Play play(plan,nullptr);
    REQUIRE(play.colliderCells()==0);
    const auto plots=gen::planCell(plan,{});
    REQUIRE_FALSE(plots.empty());
    const auto& building=plots.front();
    const auto box=gen::buildingBoxes(building).front();
    const glm::dvec2 hit(box.centre.x,box.centre.z);
    play.battleImpact(hit,true,false);
    CHECK_FALSE(play.particles().empty());
    REQUIRE(play.fires().state({},building.seed));
    CHECK(play.fires().state({},building.seed)->burning());
    play.battleImpact(hit,true,true);
    const auto& hitState=*play.fires().state({},building.seed);
    CHECK((hitState.steel ? hitState.breaches.size()==1 : hitState.stage==fire::Stage::Collapsed));
    CHECK(play.colliderCells()==0);
}

TEST_CASE("battle damage: an occupied skyline tile stays resident until its ruined replacement arrives" * doctest::test_suite("full")) {
    const auto& plan=plan42();
    const world::FarTile centre{0,0,0};
    const auto normal=world::farTerrain(plan,centre).size();
    auto damage=std::make_shared<fire::Cell>();
    damage->coord={};
    for (const auto& plot:gen::planCell(plan,{})) {
        fire::Structure ruin;
        ruin.seed=plot.seed;
        ruin.stage=fire::Stage::Rubble;
        damage->buildings.push_back(ruin);
    }
    REQUIRE_FALSE(damage->buildings.empty());
    World world(std::make_shared<stream_test::Content>(8),2);
    int replacements=0;
    bool covered=false;
    const auto advance=[&](std::size_t budget=1<<20) {
        const auto updates=world.update({128,128},budget,false,5000.);
        for (const auto& tile:updates.farEvictions) CHECK_FALSE(tile==centre);
        for (const auto& m:updates.farUploads) {
            if (m.tile!=centre) continue;
            if (covered) {
                ++replacements;
                REQUIRE(m.ruins);
                REQUIRE(m.ruins->contains(grid::key({})));
                CHECK(m.ruins->at(grid::key({}))->buildings.size()==damage->buildings.size());
                CHECK(m.mesh.indices.size()!=normal);
                CHECK_FALSE(m.mesh.empty());
            }
            covered=true;
        }
        return world.idle();
    };
    stream_test::until(advance);
    REQUIRE(covered);
    world.applyDamage({damage});
    CHECK_FALSE(advance(0));
    CHECK(replacements==0);
    stream_test::until(advance);
    CHECK(replacements==1);
    auto scorched=std::make_shared<fire::Cell>(*damage);
    scorched->marks.push_back({{64,5,20},{},10,true});
    world.applyDamage({scorched});
    stream_test::until(advance);
    CHECK(replacements==1);
}

TEST_CASE("dropped bomb checks the nearest wall for demolition and ignition") {
    const grid::CellCoord c{1,2};
    for (auto type:{gen::BuildingType::Office,gen::BuildingType::HighRise,
                    gen::BuildingType::Warehouse,gen::BuildingType::Victorian}) {
        auto p=target(type);
        p.forward={0,1};
        const auto boxes=gen::buildingBoxes(p);
        REQUIRE_FALSE(boxes.empty());
        auto x=-1.e6f,z=0.f;
        for (auto& b:boxes) {
            const float edge=b.centre.x+b.half.x;
            if (edge>x) x=edge,z=b.centre.z;
        }
        fire::Scene fires;
        const auto strike=[&](float gap) {
            const auto at=grid::cellOrigin(c)+glm::dvec2(x+gap,z);
            fires.impact(p,c,at,blast::FighterBomb::radius,true,blast::FighterBomb::core);
        };
        strike(20.3f);
        CHECK_FALSE(fires.state(c,p.seed));
        strike(19.9f);
        REQUIRE(fires.state(c,p.seed));
        CHECK(fires.state(c,p.seed)->burning());
        strike(10.2f);
        CHECK(fires.state(c,p.seed)->burning());
        strike(10.f);
        const auto& damage=*fires.state(c,p.seed);
        if (type==gen::BuildingType::Victorian) CHECK(damage.stage==fire::Stage::Collapsed);
        else {
            CHECK(damage.steel);
            CHECK_FALSE(damage.ruined());
            CHECK(damage.breaches.size()==1);
        }
    }
}

TEST_CASE("dropped bomb uproots, strips and lights separate tree bands across a cell seam") {
    fire::Scene scene;
    const grid::CellCoord c{1,0};
    std::vector<fire::Trunk> trees;
    for (float d:{10.f,10.1f,15.f,15.1f,25.f,25.1f})
        trees.push_back({{d-1.f,3.f,27.f},.3f,3,2,11});
    scene.load(c,trees);
    scene.light({c,trees[1]});
    for (int i=0;i<2;++i) {
        scene.scorch(c,{{-1,3,27},{},blast::FighterBomb::radius,false,true},true);
        const auto* damage=scene.changes(c);
        REQUIRE(damage);
        REQUIRE(damage->uprooted.size()==1);
        CHECK(damage->missing(trees[0].base));
        REQUIRE(damage->trees.size()==2);
        CHECK(damage->trees.back().base==trees[2].base);
        REQUIRE(scene.embers().size()==2);
        CHECK(scene.embers().front().tree.trunk.base==trees[3].base);
        CHECK(scene.embers().back().tree.trunk.base==trees[4].base);
    }
}

TEST_CASE("dropped bomb applies a 20 m blast and a single report even away from the player") {
    const auto& plan=plan42();
    Play play(plan,nullptr);
    const auto plots=gen::planCell(plan,{});
    REQUIRE_FALSE(plots.empty());
    const auto b=gen::buildingBoxes(plots.front()).front();
    const auto at=glm::dvec3(b.centre);
    auto& contacts=play.forces();
    MilitaryDraw inner{MilitaryKind::Tank,at+glm::dvec3(19.7,-1.,0),0};
    inner.key=battle::key(9,1,12);
    MilitaryDraw outer{MilitaryKind::Tank,at-glm::dvec3(20.1,1.,0),0};
    outer.key=battle::key(9,2,12);
    contacts.begin();
    contacts.add(inner);
    contacts.add(outer);
    contacts.finish(play,0);
    play.bombBurst(at,{0,-1,0});
    CHECK(contacts.health(inner.key)==0.f);
    CHECK(contacts.health(outer.key)==1.f);
    REQUIRE(play.detonations().size()==1);
    CHECK(play.detonations()[0].heavy);
    REQUIRE(play.fires().state({},plots.front().seed));
    const auto& impact=*play.fires().state({},plots.front().seed);
    CHECK((impact.steel ? impact.breaches.size()==1 : impact.stage==fire::Stage::Collapsed));
    const auto* damage=play.fires().changes({});
    REQUIRE(damage);
    REQUIRE_FALSE(damage->marks.empty());
    CHECK(damage->marks.back().radius==20.f);
    CHECK_FALSE(play.particles().empty());
}

TEST_CASE("dropped bomb removes parked meshes beyond the collider ring and respects later overlapping blasts") {
    fire::Scene scene;
    scene.scorch({},{{32,0,32},{},20,true,true},true);
    scene.scorch({},{{35,0,32},{},20,true,true},true);
    const auto* damage=scene.changes({});
    REQUIRE(damage);
    CHECK(damage->bombed({32,0,32}));
    CHECK(damage->bombed({54,0,32}));
    CHECK_FALSE(damage->bombed({56,0,32}));
    gen::Instances props;
    for (float x:{32,54,56}) props.data.push_back({{x,0,32},0,{1,1,1},1});
    props.groups={{gen::Model::Sedan,0,3}};
    std::vector<Vertex> mesh;
    Vertex hedge{};
    hedge.material=unsigned(Material::Hedge);
    hedge.color={1,1,1};
    hedge.pos={32,0,32};
    mesh.push_back(hedge);
    hedge.pos.x=56;
    mesh.push_back(hedge);
    gen::burntTrees(mesh,props,*damage,0);
    CHECK(mesh.front().color.g<.1f);
    CHECK(mesh[1].color.g==1.f);
    REQUIRE(props.groups.size()==1);
    CHECK(props.groups.front().count==1);
    CHECK(props.data.front().pos.x==56.f);
}

TEST_CASE("residential structural joules separate sustained heat from direct missiles and dropped bombs") {
    using namespace fire;
    CHECK(StructuralDamage::capacity(45.f,1,true)==7*kMissileJ);
    CHECK(StructuralDamage::capacity(535.f,3,true)==18*kMissileJ);
    CHECK(kAircraftBombJ==kMissileJ*3);
    for (float half:{5.f,9.f,14.f,28.f}) {
        auto p=target(gen::BuildingType::Villa);
        p.lot={{-half,-half},{half,half}};
        p.footprint=gen::footprintOf(p.model());
        const auto box=gen::buildingBoxes(p).front();
        const glm::dvec2 at(box.centre.x,box.centre.z);
        const auto hit=glm::dvec3(at.x,box.centre.y,at.y);
        const auto initial=ignite(p,{},hit,0.).view;
        const int count=int(std::ceil(initial.damage.capacityJ/kMissileJ));
        MESSAGE("villa half lot ",half," m, ",initial.damage.capacityJ," J, ",count," missiles");
        REQUIRE(count>=7);
        REQUIRE(count<=18);
        for (bool burn:{false,true}) for (bool bomb:{false,true}) {
            Scene scene;
            fx::Particles particles;
            std::vector<fx::Source> out;
            const auto update=[&](double dt) { out.clear(); scene.update(dt,hit,particles,out); };
            if (burn) {
                scene.light(p,{},hit);
                update(8.);
                REQUIRE(scene.state({},p.seed));
                const auto& d=scene.state({},p.seed)->damage;
                CHECK(d.heatJ==doctest::Approx(d.roofJ()*8./kRoofBurnSeconds));
                CHECK(d.impactJ==0.f);
                update(7292.);
            }
            const auto state=[&] { return scene.state({},p.seed); };
            if (burn) {
                REQUIRE(state());
                CHECK(state()->damage.impactJ==0.f);
                CHECK(state()->stage<=Stage::Collapsed);
            }
            const int needed=bomb ? (count+2)/3 : count;
            for (int i=1;i<=needed;++i) {
                if (bomb) scene.impact(p,{},at,20.f,true,10.f,hit.y);
                else scene.impact(p,{},at,5.5f,true,5.5f,hit.y,Payload::Missile);
                update(4.);
                REQUIRE(state());
                const auto& d=state()->damage;
                CHECK(d.impactJ==std::min(d.capacityJ,i*(bomb ? kAircraftBombJ : kMissileJ)));
                CHECK((state()->stage==Stage::Rubble)==(i==needed));
                CHECK((state()->stage>=Stage::Shell)==d.wallsGone());
            }
        }
    }
}

#include "roof_damage_checks.hpp"
