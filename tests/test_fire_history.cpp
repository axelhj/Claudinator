#include "fire_history.hpp"
#include "forest_fire.hpp"

#include <doctest.h>
#include <chrono>

namespace {
constexpr grid::CellCoord remote{-24,35}, across{-23,35};
const auto charts=town::planet(42);

struct Fixture {
    fire::Scene scene;
    fx::Particles fx;
    std::vector<fx::Source> sources;
    fire::History history{charts.front()};

    void pass(double seconds,bool block=true) {
        sources.clear();
        scene.update(seconds,{},fx,sources);
        history.tick(seconds,{},scene);
        if (block) history.finish(scene);
    }
    saves::Snapshot checkpoint() {
        saves::Snapshot snapshot;
        snapshot.region.fireTime=scene.seconds();
        snapshot.region.embers=scene.embers();
        snapshot.region.fires=scene.active();
        history.capture(snapshot,scene);
        return snapshot;
    }
};

fire::Trunk tree(float x,float z=16) { return {{x,32,z},.21f,4,.9f,12}; }
struct Folder {
    std::filesystem::path path=std::filesystem::temp_directory_path()/
        ("fire-cycle-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    ~Folder() {
        std::error_code ec;
        for (auto& f:std::filesystem::directory_iterator(path,ec)) std::filesystem::remove(f.path(),ec);
        std::filesystem::remove(path,ec);
    }
};
}

TEST_CASE("fire history: a thousand simultaneous nearby ignitions retain a flame each") {
    Fixture f;
    for (int i=0;i<1000;++i) {
        const auto trunk=tree(4.f+float(i%40)*5,4.f+float(i/40)*5);
        for (int j=0;j<2;++j) f.scene.light({{},trunk});
    }
    std::optional<fx::Particle> previous;
    for (int frame=0;frame<80;++frame) {
        f.pass(1./60.);
        f.fx.update(f.sources,{3,0},1.f/60);
        CHECK(f.scene.embers().size()==1000);
        const auto& particles=f.fx.all();
        CHECK(particles.size()<=fx::Particles::kMax);
        CHECK(std::count_if(particles.begin(),particles.end(),[](auto& p) {
            return p.anchored && p.kind==fx::Kind::Fire;
        })==1000);
        const auto first=std::find_if(particles.begin(),particles.end(),[](auto& p){return p.anchored;});
        REQUIRE(first!=particles.end());
        if (previous) CHECK(first->age!=previous->age);
        previous=*first;
    }
    f.history.tick(1.,{4.e6,4.e6},f.scene);
    CHECK(f.scene.embers().empty());
    CHECK(f.checkpoint().region.embers.size()==1000);
    f.history.tick(1.,{},f.scene);
    CHECK(f.scene.embers().size()==1000);
}

TEST_CASE("fire history: the stand index matches a full search at plot and cell edges") {
    for (int count:{0,25,63,64,2000,7200}) {
        fire::Neighbours index;
        std::vector<fire::Trunk> stand;
        Rng random(4567);
        for (int i=0;i<count;++i) stand.push_back(tree(random.uniform(-5.f,261.f),random.uniform(-5.f,261.f)));
        for (auto mode:{fire::Transfer::Spot,fire::Transfer::Crown,fire::Transfer::Grass}) {
            const auto reach=fire::transferRadius(mode);
            for (double x:{-16.,0.,16.,31.9,127.5,240.,256.,268.}) for (double z:{-6.,17.,80.,165.,256.}) {
                std::vector<bool> expected(count,false);
                int duplicates=0;
                for (int i=0;i<count;++i) {
                    const auto p=stand[i].base;
                    expected[i]=std::abs(p.x-x)<=reach && std::abs(p.z-z)<=reach;
                }
                index.each(stand,{x,z},reach,x*1000.+z+reach*1.e6,[&](const fire::Trunk& t) {
                    const auto id=&t-stand.data();
                    if (!expected[id]) ++duplicates;
                    expected[id]=false;
                    return true;
                });
                CHECK(duplicates==0);
                CHECK(std::count(expected.begin(),expected.end(),true)==0);
            }
        }
    }
}

TEST_CASE("fire history: summer spotting crosses sparse crowns, winter and cliffs interrupt it") {
    for (bool summer:{true,false}) {
        Fixture f;
        f.scene.summer=summer;
        std::vector<fire::Trunk> roots;
        for (int z=0;z<20;++z) {
            roots.push_back(tree(4,8+z*10));
            roots.push_back(tree(12,8+z*10));
            f.scene.light({{},roots[roots.size()-2]});
        }
        f.scene.load({},roots);
        f.pass(15.);
        CHECK(f.scene.embers().size()==20);
        f.pass(10.);
        if (summer) CHECK(f.scene.embers().size()>=34);
        else CHECK(f.scene.embers().size()==20);
    }
    auto high=tree(10);
    high.base.y+=38;
    CHECK_FALSE(fire::transfers({{},tree(2)},{{},high},fire::Transfer::Spot,nullptr));
}

TEST_CASE("fire history: unattended wildfire travels beyond a cell, chars trunks and settles") {
    Fixture f;
    std::vector<fire::Trunk> neighbours;
    for (int i=0;i<13;++i) {
        const auto root=tree(252,12+i*16);
        f.scene.light({remote,root});
        for (int n=0;n<6;++n) neighbours.push_back(tree(4+n*8,12+i*16));
    }
    f.scene.load(across,neighbours);
    f.scene.unload(across);
    f.pass(0.);
    REQUIRE(f.scene.embers().empty());
    f.pass(59.);
    CHECK(f.history.report().cycles==0);
    f.pass(1.);
    const auto stats=f.history.report();
    CHECK(stats.cycles==1);
    CHECK(stats.seconds<2.);
    CHECK(stats.spots>6);
    CHECK(stats.cells==2);
    CHECK(stats.bytes>neighbours.size()*sizeof(fire::Trunk));
    CHECK(stats.bytes<fire::History::kMemory);
    f.pass(60.);
    REQUIRE(f.scene.changes(remote));
    CHECK(f.scene.changes(remote)->trees.size()==13);
    REQUIRE(f.scene.changes(across));
    CHECK(f.scene.changes(across)->trees.size()>6);
    for (int minute=0;minute<12;++minute) f.pass(60.);
    CHECK(f.history.report().cells==0);
    CHECK(f.history.report().bytes==0);
    CHECK(f.checkpoint().region.embers.empty());
    CHECK(f.scene.changes(across)->trees.size()>15);
    const auto snag=f.scene.changes(across)->trees.front();
    f.scene.light({across,snag});
    CHECK(f.scene.embers().empty());
}

TEST_CASE("fire history: loading a cell during a minute invalidates the background copy") {
    Fixture f;
    f.scene.light({remote,tree(10)});
    f.pass(0.);
    f.pass(90.,false);
    f.scene.load(remote,{tree(10)});
    f.scene.breakDisplay(remote,1);
    f.history.finish(f.scene);
    CHECK(f.history.report().discarded==1);
    CHECK(f.scene.embers().size()==1);
    REQUIRE(f.scene.changes(remote));
    CHECK(f.scene.changes(remote)->showroomGlass==2);
    f.pass(.01);
    CHECK(f.scene.changes(remote)->trees.size()==1);
    CHECK(f.scene.changes(remote)->showroomGlass==2);
}

TEST_CASE("fire history: roof heat and window damage continue away from the player") {
    Fixture f;
    gen::Placement p;
    p.type=gen::BuildingType::Victorian;
    p.lot={{-25,-24},{25,24}};
    p.centre={40,81};
    p.forward={0,1};
    p.base=12;
    p.footing=11;
    for (p.seed=1;rng::hash(p.seed,0xF1AE)%10>=7;++p.seed) {}
    p.footprint=gen::footprintOf(p.model());
    const auto at=grid::cellOrigin(remote)+glm::dvec2(p.centre);
    f.scene.light(p,remote,{at.x,14.,at.y});
    f.pass(0.);
    CHECK(f.scene.active().empty());
    REQUIRE(f.checkpoint().region.fires.size()==1);
    f.pass(60.);
    const auto* damaged=f.scene.state(remote,p.seed);
    REQUIRE(damaged);
    CHECK(damaged->stage==fire::Stage::Vented);
    CHECK(damaged->damage.heatJ>0.);
    f.pass(fire::kRoofBurnSeconds);
    const auto* final=f.scene.state(remote,p.seed);
    REQUIRE(final);
    CHECK(final->stage==fire::Stage::Collapsed);
    CHECK_FALSE(final->damage.wallsGone());
    CHECK(f.history.report().cells==0);
    CHECK(f.checkpoint().region.fires.empty());
}

TEST_CASE("fire history: remote SQLite changes survive return, preserving panels, glass and chart layout") {
    Folder folder;
    saves::Location local{folder.path/"seed.sqlite3",42,678,0};
    auto foreign=local;
    foreign.region=7;
    foreign.fingerprint=0xff0000088d3700a9ull;
    saves::Snapshot original;
    original.clock={9,49.,112.};
    auto& r=original.region;
    r.fireTime=22.;
    r.embers.push_back({{remote,tree(5)},16.});
    r.burning.push_back({remote,8,{5,2},{},4,36});
    r.stands.push_back({remote,{tree(5),tree(13),tree(21)}});
    r.battles.nextSeed=867;
    auto& d=original.cells.emplace_back();
    d.damage.coord=remote;
    d.damage.showroomGlass=1;
    d.glass.push_back({777,{}});
    d.panels.emplace_back().index=123;
    REQUIRE(saves::write(foreign,original,true));
    auto patches=saves::otherFires(local);
    REQUIRE(patches.size()==1);
    CHECK(patches[0].region.stands.front().roots.size()==3);
    Fixture f;
    f.history.resume(std::move(patches));
    f.pass(120.);
    CHECK(f.history.report().processed==1);
    CHECK(f.history.report().detailed==0);
    CHECK_FALSE(f.scene.changes(remote));
    auto outgoing=f.checkpoint();
    REQUIRE(outgoing.away.size()==1);
    ++outgoing.away.front().fingerprint;
    REQUIRE(saves::write(local,outgoing,true));
    saves::Snapshot old;
    REQUIRE(saves::read(foreign,old)==saves::Result::Loaded);
    CHECK(old.region.fireTime==22.);
    f.history.saved(false);
    outgoing=f.checkpoint();
    REQUIRE(outgoing.away.size()==1);
    REQUIRE(saves::write(local,outgoing,false));
    f.history.saved(true);
    REQUIRE(saves::read(foreign,old)==saves::Result::Loaded);
    CHECK(old.region.fireTime==142.);
    CHECK(old.region.battles.nextSeed==867);
    REQUIRE(old.cells.size()==1);
    const auto& cell=old.cells.front();
    CHECK(cell.damage.showroomGlass==1);
    CHECK(cell.damage.burntFence({5,2}));
    CHECK_FALSE(cell.damage.trees.empty());
    CHECK(cell.glass.at(0).seed==777);
    CHECK(cell.panels.at(0).index==123);
    f.pass(125.);
    REQUIRE(saves::write(local,f.checkpoint(),false));
    f.history.saved(true);
    CHECK_FALSE(saves::otherFires(local).empty());
    f.pass(fire::kEmberLife+120.);
    REQUIRE(saves::write(local,f.checkpoint(),false));
    f.history.saved(true);
    CHECK(saves::otherFires(local).empty());
    CHECK(f.history.report().bytes==0);
}

TEST_CASE("fire history: wrapped distance covers this planet and treats ocean seams as adjacent") {
    for (const auto& here:charts) for (const auto& there:charts)
        CHECK(fire::History::distance(here,{},there.id,{111,222})<fire::History::kRange);
    for (const auto& here:charts) for (int axis:{0,1}) {
        auto focus=glm::dvec2(0.);
        focus[axis]=town::kChartSpan*.5;
        const auto there=town::locate(here,focus);
        focus[axis]-=10.;
        CHECK(there.region!=here.id);
        CHECK(fire::History::distance(here,focus,there.region,grid::cellAt(there.local.x,there.local.y))<250.);
    }
    CHECK(fire::History::distance(charts[0],{0,0},0,{4000,0})>fire::History::kDetail);
}

TEST_CASE("fire history: sparse faraway fires share one budget and release their index after settling") {
    Fixture f;
    constexpr int count=8192;
    for (int i=0;i<count;++i) {
        const grid::CellCoord c{i+15000,23000-i};
        f.scene.light({c,tree(12)});
    }
    f.pass(0.);
    const auto size=f.history.report().bytes;
    CHECK(f.history.report().cells==count);
    CHECK(size>=sizeof(fire::Ember)*count);
    CHECK(size<fire::History::kMemory);
    f.pass(60.);
    const auto first=f.history.report();
    CHECK(first.seconds<2.);
    CHECK(first.detailed==0);
    CHECK(first.processed>0);
    CHECK(first.cycles==1);
    MESSAGE("One background minute, " << first.processed << " out of " << count
        << " indexed cells, " << size << " bytes, " << first.seconds << " s");
    for (int i=0;i<8 && f.history.report().cells;++i) f.pass(60.);
    CHECK(f.history.report().cells==0);
    CHECK(f.history.report().bytes==0);
    REQUIRE(f.scene.changes({15000,23000}));
    CHECK(f.scene.changes({15000,23000})->trees.size()==1);
    REQUIRE(f.scene.changes({15000+count-1,23000-count+1}));
    CHECK(f.scene.changes({15000+count-1,23000-count+1})->trees.size()==1);
}

TEST_CASE("fire history: shrubs burn away in unloaded cells and stay gone after a save round trip") {
    Fixture f;
    const fire::Trunk bush{{16,32,12},.55f,0.f,.286f,.9f};
    f.scene.light({remote,bush});
    f.pass(0.);
    REQUIRE(f.scene.embers().empty());
    saves::Region active;
    REQUIRE(saves::decode(saves::encode(f.checkpoint().region),active));
    REQUIRE(active.embers.size()==1);
    CHECK(active.embers.front().tree.trunk.shrub());
    f.pass(60.);
    REQUIRE(f.scene.changes(remote));
    saves::Cell after,restored;
    after.damage=*f.scene.changes(remote);
    REQUIRE(saves::decode(saves::encode(after),restored));
    CHECK(restored.damage.missing(bush.base));
    CHECK(restored.damage.trees.empty());
    CHECK(f.checkpoint().region.embers.empty());
}

#include "wildfire_checks.hpp"
#include "province_fire.hpp"
#include "fire_front_checks.hpp"

#include "gen/colliders.hpp"
#include "gen/forest.hpp"
#include "gen/vegetation.hpp"
#include "province_survey.hpp"
#include <cstdio>

TEST_CASE("fire history: five hours of offline summer spread in a generated forest" * doctest::test_suite("benchmark")) {
    const auto frame=town::province::startingArea(charts[town::kJungleRegion]);
    const town::Plan plan(frame);
    saves::Region burn;
    burn.fireTime=60.;
    burn.fireSavedAt=500.;
    burn.summer=true;
    const auto origin=plan.startCentre();
    for (int i=0;i<80 && burn.embers.empty();++i) {
        const auto p=origin+glm::dvec2(12350.+i*317.,-8260.-i*129.);
        if (gen::canopyAt(plan,p).density<.8f) continue;
        const auto cell=grid::cellAt(p.x,p.y);
        auto fuel=gen::fireRoots(gen::plantCell(plan,cell,1));
        if (fuel.size()<380) continue;
        for (const auto& t:fuel) {
            if (t.shrub() || t.crown<2.f || glm::length(glm::vec2(t.base.x,t.base.z)-128.f)>18.) continue;
            burn.embers.push_back({{cell,t},burn.fireTime});
        }
        if (!burn.embers.empty()) std::printf("Summer forest at %d,%d, %zu roots, %zu initially burning\n",
                                              cell.x,cell.z,fuel.size(),burn.embers.size());
    }
    REQUIRE_FALSE(burn.embers.empty());
    const auto first=burn.embers.front().tree.at();
    std::vector<saves::Cell> cells;
    for (int elapsed:{180,1800,3600,10800,18000}) {
        const auto start=std::chrono::steady_clock::now();
        REQUIRE(fire::History::recover(frame,frame.id,burn,cells,500.+elapsed,&plan));
        const double seconds=std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();
        std::size_t snags=0,shrubs=0,patches=0;
        double reach=0.;
        for (const auto& saved:cells) {
            patches+=std::popcount(saved.damage.burntPatches);
            for (int i=0;i<64;++i) if ((saved.damage.burntPatches>>i)&1u) {
                const auto p=grid::cellOrigin(saved.damage.coord)+glm::dvec2(i%8+.5,i/8+.5)*32.;
                reach=std::max(reach,glm::distance(p,glm::dvec2(first.x,first.z)));
            }
            snags+=saved.damage.trees.size();
            shrubs+=saved.damage.uprooted.size();
            for (const auto& tree:saved.damage.trees)
                reach=std::max(reach,glm::distance(fire::Tree{saved.damage.coord,tree}.at(),first));
        }
        std::printf("Offline %5d s, %.3f s catch-up, %zu cells, %zu active, %zu snags, %zu shrubs, %zu forest patches, %.1f m reach\n",
                     elapsed,seconds,cells.size(),burn.embers.size(),snags,shrubs,patches,reach);
        std::fflush(stdout);
        if (!burn.burningNow()) break;
    }
    CHECK_FALSE(burn.burningNow());
}

#include "fire_history_events.hpp"
