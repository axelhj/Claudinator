#include "save_game.hpp"
#include "campaign.hpp"
#include "play.hpp"
#include "shared_plan.hpp"

#include <doctest.h>
#include <chrono>
#include <thread>

namespace {
struct Folder {
    std::filesystem::path path;
    Folder() {
        path=std::filesystem::temp_directory_path()/
            ("town-state-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        REQUIRE(std::filesystem::create_directory(path));
    }
    ~Folder() {
        std::error_code ec;
        for (auto& f:std::filesystem::directory_iterator(path,ec)) std::filesystem::remove(f.path(),ec);
        std::filesystem::remove(path,ec);
    }
};
}

TEST_CASE("world save: binary cells round trip typed data and reject partial records") {
    saves::Cell c;
    c.damage.coord={-345,821};
    c.damage.showroomGlass=3;
    c.damage.excavations.push_back({123,{91,5,85},{0,1},7,true,true,true,true});
    c.damage.burntFences.push_back({4,19});
    c.damage.trees.push_back({{15,8,2},.8f,6.f,3.f,10.f});
    c.glass.push_back({0xffffffff00000002ull,{{2,1,{{-1,6},{2,8}}}}});
    c.panels.push_back({77,{1,2,3},{},{},{100001.5,65.,-7589.25},{0,0,0,1},false});
    c.damage.buildings.emplace_back().damage={1.f,.375f,0.f};
    c.damage.buildings.emplace_back().damage={36e6f,12e6f,3.5e6f};
    auto data=saves::encode(c);
    saves::Cell copy;
    REQUIRE(saves::decode(data,copy));
    auto current=copy.damage.buildings.at(1).damage;
    CHECK(current.heatJ==3.5e6f);
    CHECK(current.impactJ==12e6f);
    current.retain(copy.damage.buildings.front().damage);
    CHECK(current.impactJ==13.5e6f);
    CHECK(copy.damage.coord==c.damage.coord);
    CHECK(copy.damage.excavations==c.damage.excavations);
    CHECK(copy.damage.burntFences==c.damage.burntFences);
    CHECK(copy.damage.trees.at(0).tip()==10.f);
    CHECK(copy.glass.at(0).seed==c.glass.front().seed);
    CHECK(copy.glass.at(0).panes.at(0).opening.min==glm::vec2(-1,6));
    CHECK(copy.panels.at(0).at==c.panels.front().at);
    for (std::size_t n=0;n<data.size();++n)
        CHECK_FALSE(saves::decode(std::span(data).first(n),copy));
    data[8]=data[9]=data[10]=data[11]=255;
    CHECK_FALSE(saves::decode(data,copy));
}

TEST_CASE("world save: incremental damage is isolated by seed and region with a shared day clock") {
    Folder folder;
    auto home=saves::location(folder.path,plan42());
    auto away=home;
    away.region=2;
    saves::Snapshot s;
    CHECK(saves::read(home,s)==saves::Result::Empty);
    s.clock={74881,3578.25,831.7};
    s.cells.emplace_back().damage.coord={2,17};
    s.cells[0].damage.showroomGlass=2;
    REQUIRE(saves::write(home,s,true));
    s.cells[0].damage.coord={3,-14};
    s.cells[0].damage.showroomGlass=1;
    REQUIRE(saves::write(home,s,false));
    s.cells[0].damage.coord={-1,99};
    s.clock.daylight=4765.8;
    s.record.total=7'100'000'000;
    s.record.spawn=100;
    s.record.pending.push_back({{4,5},180.,100,123});
    REQUIRE(saves::write(away,s,true));
    saves::Snapshot restored;
    REQUIRE(saves::read(home,restored)==saves::Result::Loaded);
    CHECK(restored.clock.steps==74881);
    CHECK(restored.clock.daylight==4765.8);
    CHECK(restored.record.total==7'100'000'000);
    CHECK(restored.record.spawn==100);
    REQUIRE(restored.record.pending.size()==1);
    CHECK(restored.record.pending.front().witness==0);
    REQUIRE(restored.cells.size()==2);
    CHECK(restored.cells[0].damage.showroomGlass==2);
    CHECK(restored.cells[1].damage.showroomGlass==1);
    auto other=home;
    other.seed++;
    saves::Snapshot none;
    CHECK(saves::read(other,none)==saves::Result::Empty);
    CHECK(none.cells.empty());
    ++home.fingerprint;
    CHECK(saves::read(home,none)==saves::Result::GlobalClock);
    CHECK(none.record.total==7'100'000'000);
    CHECK(none.cells.empty());
    REQUIRE(saves::write(home,none,true));
    REQUIRE(saves::read(home,none)==saves::Result::Loaded);
    CHECK(none.cells.empty());
    saves::Snapshot remote;
    REQUIRE(saves::read(away,remote)==saves::Result::Loaded);
    REQUIRE(remote.cells.size()==1);
    CHECK(remote.cells[0].damage.coord==grid::CellCoord{-1,99});
}

TEST_CASE("world save: quit during autosave restores the latest destruction and continues the fire clock") {
    Folder folder;
    const auto& plan=plan42();
    const grid::CellCoord c{-4,13};
    const auto origin=grid::cellOrigin(c);
    gen::Placement p;
    p.type=gen::BuildingType::Victorian;
    p.seed=42;
    p.lot={{-25,-24},{25,24}};
    p.footprint=gen::footprintOf(p.model());
    p.centre={40,81};
    p.forward={.6f,.8f};
    p.base=12;
    p.footing=11;
    const auto hit=glm::dvec3(origin.x+40,13,origin.y+81);
    fx::Particles fx;
    std::vector<fx::Source> out;
    {
        Play play(plan,nullptr);
        battle::Campaign campaign(plan,{});
        WorldSave save(folder.path,plan,play,campaign);
        CHECK_FALSE(save.loaded());
        auto& f=play.fires();
        f.light(p,c,hit);
        f.light({c,{{120,20,45},.5f,3,2,12}});
        f.update(17.,hit,fx,out);
        f.breakDisplay({0,0},0);
        f.takeUpdates();
        save.tick(17.,101.75);
        f.breakDisplay({0,0},1);
        f.scorch({1,1},{{44,5,34},{},12,true,true},true);
        f.burnFence(c,{4,15});
        f.demolish({2,3},p);
        f.takeUpdates();
        save.tick(.25,102.);
    }
    {
        Play play(plan,nullptr);
        battle::Campaign campaign(plan,{});
        WorldSave save(folder.path,plan,play,campaign);
        REQUIRE(save.loaded());
        CHECK(save.daylight()==102.);
        auto& f=play.fires();
        CHECK(f.takeUpdates().size()==4);
        REQUIRE(f.changes({0,0}));
        CHECK(f.changes({0,0})->showroomGlass==3);
        REQUIRE(f.changes({1,1}));
        CHECK(f.changes({1,1})->bombed({44,0,34}));
        REQUIRE(f.state({2,3},42));
        CHECK(f.state({2,3},42)->ruined());
        REQUIRE(f.changes(c));
        CHECK(f.changes(c)->burntFence({4,15}));
        REQUIRE(f.state(c,42));
        CHECK(f.state(c,42)->stage==fire::Stage::Room);
        CHECK(f.seconds()==17.);
        CHECK(f.embers().size()==1);
        REQUIRE(f.active().size()==1);
        f.update(43.,hit,fx,out);
        CHECK(f.state(c,42)->stage==fire::Stage::Vented);
        CHECK(f.seconds()==60.);
        save.tick(.1,102.1);
        REQUIRE(save.flush());
    }
}

TEST_CASE("world save: resumed fight keeps its site and current turn without firing a second opening volley") {
    Folder folder;
    const auto& plan=plan42();
    auto sites=battle::locateAll(plan);
    REQUIRE(sites.size()>=2);
    sites={sites[1]};
    battle::CampaignState initial;
    {
        Play play(plan,nullptr);
        battle::Campaign campaign(plan,sites);
        WorldSave save(folder.path,plan,play,campaign);
        campaign.stage(play,7.25);
        initial=campaign.checkpoint();
        REQUIRE(initial.fronts.size()==1);
        CHECK(initial.fronts[0].turn>sites[0].opening.warmup);
        save.tick(1.,132.);
    }
    {
        Play play(plan,nullptr);
        battle::Campaign campaign(plan,sites);
        WorldSave save(folder.path,plan,play,campaign);
        REQUIRE(save.loaded());
        const auto& state=initial.fronts[0];
        REQUIRE(campaign.sites().size()==1);
        CHECK(campaign.sites().front().centre==state.site.centre);
        CHECK(campaign.sites().front().opening.seed==state.site.opening.seed);
        const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(90);
        while (campaign.mapUnits(state.site.centre).empty() && std::chrono::steady_clock::now()<until)
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        REQUIRE_FALSE(campaign.mapUnits(state.site.centre).empty());
        auto resumed=campaign.checkpoint();
        REQUIRE(resumed.fronts.size()==1);
        CHECK(resumed.fronts[0].turn==state.turn);
        CHECK(resumed.fronts[0].clock==state.clock);
        CHECK(resumed.fronts[0].fraction==doctest::Approx(state.fraction));
        CHECK(play.detonations().empty());
    }
}

TEST_CASE("world save: resume the roof impact and independent high-rise fires without replaying debris") {
    Folder folder;
    const auto& plan=plan42();
    const grid::CellCoord c{1,1};
    const auto origin=grid::cellOrigin(c);
    gen::Placement tower;
    tower.type=gen::BuildingType::HighRise;
    tower.seed=42;
    tower.forward={.6f,.8f};
    tower.centre={112,120};
    tower.lot={{-25,-24},{25,24}};
    tower.footprint=gen::footprintOf(tower.model());
    tower.base=30;
    tower.footing=29;
    auto rooms=*gen::interiorPlan(tower,origin);
    REQUIRE(rooms.floors.size()>=4);
    const auto wall=[&](int i,float x) {
        const auto& floor=rooms.floors[i];
        return rooms.world({floor.bounds.centre().x+x,floor.base+1.6f,floor.bounds.max.y});
    };
    auto house=tower;
    house.seed=43;
    house.type=gen::BuildingType::Victorian;
    house.centre={56,60};
    house.footprint=gen::footprintOf(house.model());
    const auto houseHit=glm::dvec3(origin.x+56.,31.,origin.y+60.);
    const auto hit=wall(1,-4);
    std::size_t savedOpenings=0;
    fx::Particles fx;
    std::vector<fx::Source> out;
    {
        Play play(plan,nullptr);
        battle::Campaign campaign(plan,{});
        WorldSave save(folder.path,plan,play,campaign);
        auto& f=play.fires();
        f.impact(tower,c,{hit.x,hit.z},20.f,true,10.f,hit.y);
        f.update(.1,hit,fx,out);
        REQUIRE(f.state(c,42));
        const auto& state=*f.state(c,42);
        REQUIRE(state.breaches.size()==1);
        CHECK(state.breaches[0].bottom==rooms.floors[1].base);
        CHECK(state.breaches[0].top==rooms.floors[1].top);
        CHECK_FALSE(state.affected(rooms.local(wall(0,-4))));
        CHECK_FALSE(state.affected(rooms.local(wall(2,-4))));
        CHECK(fx.takeGlassBreaks().size()==1);
        CHECK(std::any_of(fx.all().begin(),fx.all().end(),[](const auto& p) {
            return p.kind==fx::Kind::Glass && p.size>.4f;
        }));
        CHECK(state.radius==0.f);
        f.update(74.,hit,fx,out);
        CHECK(state.stage==fire::Stage::Spread);
        REQUIRE(state.breaches.size()==1);
        f.update(2.,hit,fx,out);
        CHECK(state.stage==fire::Stage::Vented);
        f.light(tower,c,wall(3,4),true,4.f);
        f.light(tower,c,wall(3,-4),true,4.f);
        f.light(tower,c,wall(3,-4),true,4.f);
        for (int i=0;i<6;++i) f.light(house,c,houseHit,true);
        f.update(.7,hit,fx,out);
        savedOpenings=f.state(c,42)->breaches.size();
        CHECK(savedOpenings>3);
        CHECK(f.state(c,43)->stage==fire::Stage::Collapsed);
        save.tick(1.,102.);
    }
    {
        Play play(plan,nullptr);
        battle::Campaign campaign(plan,{});
        WorldSave save(folder.path,plan,play,campaign);
        REQUIRE(save.loaded());
        auto& f=play.fires();
        fx.clear();
        f.update(.6,hit,fx,out);
        CHECK(fx.takeGlassBreaks().empty());
        REQUIRE(f.state(c,43));
        CHECK(f.state(c,43)->stage==fire::Stage::Shell);
        f.update(2.,hit,fx,out);
        CHECK(f.state(c,43)->stage==fire::Stage::Rubble);
        REQUIRE(f.state(c,42));
        const auto& state=*f.state(c,42);
        REQUIRE(state.breaches.size()==savedOpenings);
        CHECK(f.shatter(rooms,c));
        CHECK_FALSE(f.shatter(rooms,c));
        CHECK(rooms.breaches.size()==savedOpenings);
        CHECK(state.extra.front().radius==0.f);
        f.update(13.,hit,fx,out);
        CHECK(state.extra.front().radius>0.f);
        f.update(106.,hit,fx,out);
        CHECK(state.stage==fire::Stage::Scorched);
        CHECK(state.burning());
        CHECK_FALSE(state.ruined());
        f.update(80.,hit,fx,out);
        CHECK_FALSE(state.burning());
        CHECK_FALSE(state.ruined());
        CHECK(state.breaches.size()>savedOpenings);
    }
}

TEST_CASE("tower floor: hit opens the exterior and plugs only the damaged stair landing") {
    gen::Placement p;
    p.type=gen::BuildingType::HighRise;
    p.seed=42;
    p.forward={.6f,.8f};
    p.centre={112,120};
    p.lot={{-25,-24},{25,24}};
    p.footprint=gen::footprintOf(p.model());
    p.base=30;
    p.footing=29;
    auto rooms=*gen::interiorPlan(p,{});
    REQUIRE(rooms.floors.size()>=4);
    REQUIRE(rooms.stairs);
    const auto& f=rooms.floors[1];
    const auto at=rooms.world({f.bounds.centre().x,f.base+1.6f,f.bounds.max.y});
    fire::Scene fires;
    fires.light(p,{},at,true,6.5f);
    REQUIRE(fires.shatter(rooms,{}));
    auto shell=gen::interiorShell(rooms,1);
    phys::World world;
    auto bodies=world.addStatic(shell.collision);
    world.step();
    JPH::BodyID body;
    glm::vec3 point;
    const auto blocked=[&](int level,float offset) {
        const auto& g=rooms.floors[level];
        const auto origin=rooms.world({g.bounds.centre().x+offset,g.base+1.6f,g.bounds.max.y+.55f});
        return world.castRay(glm::vec3(origin),{-p.forward.x,0,-p.forward.y},1.15f,body,point);
    };
    CHECK_FALSE(blocked(1,0));
    CHECK(blocked(1,3.2f));
    CHECK(blocked(2,0));
    const auto middle=rooms.stairs->centre();
    const auto above=rooms.world({middle.x,f.top-.28f,middle.y});
    REQUIRE(world.castRay(glm::vec3(above),{0,-1,0},f.top-f.base,body,point));
    CHECK(point.y>p.base+f.base+(f.top-f.base)*.6f);
    world.remove(bodies);
}

TEST_CASE("world save: a villa needs additional blasts after its roof fails") {
    Folder folder;
    const auto& plan=plan42();
    gen::Placement small;
    small.type=gen::BuildingType::Villa;
    small.seed=42;
    small.lot={{-11,-11},{11,11}};
    small.footprint=gen::footprintOf(small.model());
    auto large=small;
    large.seed=43;
    large.lot={{-52,-45},{52,45}};
    large.footprint=gen::footprintOf(large.model());
    fx::Particles fx;
    std::vector<fx::Source> out;
    float first=0.f;
    {
        Play play(plan,nullptr);
        battle::Campaign campaign(plan,{});
        WorldSave save(folder.path,plan,play,campaign);
        auto& f=play.fires();
        f.light(small,{}, {},true,2.45f,fire::Payload::Missile);
        f.light(large,{}, {},true);
        f.update(12.,{},fx,out);
        REQUIRE(f.state({},small.seed));
        CHECK_FALSE(f.state({},small.seed)->ruined());
        REQUIRE(f.state({},large.seed));
        CHECK(f.state({},large.seed)->stage==fire::Stage::Collapsed);
        first=f.state({},large.seed)->damage.impactJ;
        CHECK(first>0.f);
        CHECK(first==fire::kAircraftBombJ);
        save.tick(1.,90.);
        REQUIRE(save.flush());
    }
    {
        Play play(plan,nullptr);
        battle::Campaign campaign(plan,{});
        WorldSave save(folder.path,plan,play,campaign);
        REQUIRE(save.loaded());
        auto& f=play.fires();
        const auto* s=f.state({},large.seed);
        REQUIRE(s);
        CHECK(s->damage.impactJ==first);
        f.light(large,{}, {},true,7.f,fire::Payload::Napalm);
        f.update(8000.,{},fx,out);
        CHECK(s->stage==fire::Stage::Collapsed);
        CHECK(s->damage.impactJ==first);
        f.light(large,{}, {},true);
        f.update(4.,{},fx,out);
        CHECK(s->stage==fire::Stage::Collapsed);
        CHECK(f.state({},small.seed)->damage.impactJ==fire::kMissileJ);
        CHECK(s->damage.impactJ==doctest::Approx(first*2.f));
        for (int i=6;i<18;++i) {
            CHECK(s->stage!=fire::Stage::Rubble);
            f.light(large,{}, {},true,2.45f,fire::Payload::Missile);
            f.update(4.,{},fx,out);
        }
        CHECK(s->stage==fire::Stage::Rubble);
        CHECK(f.active().empty());
    }
}
