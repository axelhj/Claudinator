#include "battle_host.hpp"
#include "campaign.hpp"
#include "play.hpp"
#include "battle_site.hpp"
#include "gen/cell.hpp"
#include "shared_plan.hpp"
#include "start_region.hpp"

#include <doctest.h>
#include <algorithm>
#include <chrono>
#include <thread>

TEST_CASE("battle hosts a live Lua turn, maps both airbases and delivers each impact once") {
    const auto& plan=plan42();
    const auto site=battle::locate(plan);
    REQUIRE(site);
    MESSAGE("Battlefield x,z ",site->centre.x,", ",site->centre.y,", buildings ",site->buildings,
            ", relief ",site->relief,", strips ",glm::distance(site->centre,site->aprons[0])," / ",
            glm::distance(site->centre,site->aprons[1]));
    CHECK(site->buildings>=8);
    CHECK(site->relief>12.);
    CHECK(site->fields[0]!=site->fields[1]);
    battle::Host engine;
    for (int i=0;i<2;++i) {
        const auto& field=plan.airfields()[site->fields[i]];
        CHECK(field.military);
        CHECK(glm::distance(site->centre,field.centre)<18000.);
        CHECK(glm::distance(site->project(engine.bases()[i],engine.bases()),site->aprons[i])<1e-5);
    }
    REQUIRE(engine.turn()==486);
    CHECK(engine.units().size()>700);
    for (auto k:{battle::Kind::Tank,battle::Kind::Truck,battle::Kind::Gun,battle::Kind::AA,
                 battle::Kind::Jet,battle::Kind::Pilot,battle::Kind::Operator,battle::Kind::Ops})
        for (int side:{1,2}) CHECK(std::any_of(engine.units().begin(),engine.units().end(),
            [=](auto& u){return u.side==side && u.kind==k;}));
    unsigned bombs=0, shells=0;
    for (int i=0;i<300;++i) {
        engine.advance(1.);
        for (const auto& event:engine.events()) {
            if (event.bomb && event.direct) {
                ++bombs;
                const auto at=site->project(event.at,engine.bases());
                CHECK(glm::distance(site->centre,at)<1.);
                MESSAGE("Direct airstrike after ",i+1," sim seconds");
            } else if (event.heavy) ++shells;
        }
        engine.advance(0.);
        REQUIRE(engine.events().empty());
    }
    CHECK(bombs==1);
    CHECK(shells>=1);
    CHECK_FALSE(engine.ended());
}

TEST_CASE("battle opening plays through to the same destroyed building in the game" * doctest::test_suite("full")) {
    const auto& plan=plan42();
    Play play(plan,nullptr);
    battle::Field field(plan);
    REQUIRE(field.site());
    const auto& site=*field.site();
    for (const int index:site.fields)
        MESSAGE("Base ",index," at ",plan.airfields()[index].centre.x,", ",plan.airfields()[index].centre.y);
    const auto at=site.centre;
    const auto cell=grid::cellAt(at.x,at.y);
    const auto plots=gen::planCell(plan,cell);
    const auto eye=glm::dvec3(at.x,plan.island().ground(at)+5.,at.y);
    field.stage(play,0.);
    field.update(play,eye,0);
    REQUIRE(field.jetPosition());
    CHECK(field.hardware().size()>=3);
    People people(42);
    std::vector<int> variants;
    std::vector<glm::dvec3> positions;
    std::vector<glm::mat4> joints;
    field.drawPeople(people,variants,positions,joints);
    CHECK(positions.size()>10);
    bool seen=false;
    for (int i=0;i<334;++i) {
        field.update(play,eye,.1f);
        std::vector<weapons::Draw> rounds;
        field.incoming(rounds,eye);
        for (auto& r:rounds) if (r.visual==weapons::Visual::Bomb) seen=true;
    }
    CHECK(seen);
    CHECK(std::any_of(plots.begin(),plots.end(),[&](const auto& plot){
        const auto* damage=play.fires().state(cell,plot.seed);
        return damage && (damage->ruined() || !damage->breaches.empty());
    }));
    CHECK_FALSE(play.particles().empty());
}

TEST_CASE("battle fronts use independent openings and preserve all five distant strikes" * doctest::test_suite("full")) {
    const auto& plan=plan42();
    Play play(plan,nullptr);
    battle::Campaign campaign(plan);
    const auto& fronts=campaign.sites();
    REQUIRE(fronts.size()==5);
    for (std::size_t i=0;i<fronts.size();++i) {
        const auto& s=fronts[i];
        CAPTURE(i);
        CHECK(s.buildings>=8);
        CHECK(s.relief>10.);
        CHECK(glm::length(s.centre)<30000.);
        CHECK(glm::distance(s.centre,s.approach)<100.);
        CHECK(s.fields[0]!=s.fields[1]);
        for (std::size_t j=0;j<i;++j) {
            CHECK(glm::distance(s.centre,fronts[j].centre)>6000.);
            CHECK(s.opening.seed!=fronts[j].opening.seed);
            for (int side:{0,1}) {
                CHECK(s.fields[side]!=fronts[j].fields[1-side]);
                if (s.fields[side]==fronts[j].fields[side]) CHECK_FALSE(s.staff[side]);
            }
        }
    }
    campaign.stage(play,55.,true);
    const auto hits=play.detonations().size();
    const battle::MapUnit edge{{-150000.,0.},battle::Kind::Pilot,1};
    CHECK(edge.inRange({}));
    CHECK_FALSE(edge.inRange({.01,0.}));
    const auto units=campaign.mapUnits({});
    MESSAGE("Map units across five fronts ",units.size());
    const auto t=std::chrono::steady_clock::now();
    for (int i=0;i<20;++i) campaign.mapUnits({1.+i,0.});
    MESSAGE("Roster projection ms ",std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-t).count()/20.);
    const auto& mini=campaign.miniUnits(fronts.front().centre);
    REQUIRE(mini.size()==units.size());
    for (std::size_t i=0;i<mini.size();++i) {
        CHECK(mini[i].at==units[i].at);
        CHECK(mini[i].side==units[i].side);
        CHECK(mini[i].kind==units[i].kind);
    }
    const battle::MapUnit corner{{70.,80.},battle::Kind::Tank,2};
    CHECK_FALSE(corner.inRange({},100.));
    CHECK(corner.inRange({70.,-20.},100.));
    CHECK(units.size()>2000);
    for (int side : {1,2}) {
        for (auto kind : {battle::Kind::Infantry,battle::Kind::Tank,battle::Kind::Jet})
            CHECK(std::any_of(units.begin(),units.end(),[&](const auto& u){return u.side==side && u.kind==kind;}));
    }
    const glm::dvec2 observer(140000.,0.);
    const auto count=std::count_if(units.begin(),units.end(),[&](const auto& u) {
        return glm::distance(observer,u.at)<=150000.;
    });
    CHECK(count>0);
    CHECK(std::size_t(count)<units.size());
    CHECK(campaign.mapUnits(observer).size()==std::size_t(count));
    CHECK(campaign.mapUnits({300000.,0.}).empty());
    CHECK(campaign.mapUnits({}).size()==units.size());
    for (const auto& site:fronts) {
        CAPTURE(site.opening.seed);
        const auto cell=grid::cellAt(site.centre.x,site.centre.y);
        const auto buildings=gen::planCell(plan,cell);
        CHECK(std::any_of(buildings.begin(),buildings.end(),[&](const auto& b){
            const auto* damage=play.fires().state(cell,b.seed);
            return damage && (damage->ruined() || !damage->breaches.empty());
        }));
        CHECK(std::any_of(play.detonations().begin(),play.detonations().end(),[&](const auto& event) {
            return event.heavy && glm::distance(site.centre,glm::dvec2(event.at.x,event.at.z))<1.;
        }));
    }
    for (int i=0;i<10;++i) campaign.update(play,{0.,250.,0.},0.f);
    CHECK(play.detonations().size()==hits);
    play.stageFire(32.,{0.,250.,0.});
    CHECK(play.particles().empty()); // Burst debris has aged out, the columns persist.
    const auto smoke=play.smokeSources();
    for (const auto& site:fronts)
        CHECK(std::any_of(smoke.begin(),smoke.end(),[&](auto& source) {
            return glm::distance(site.centre,glm::dvec2(source.at.x,source.at.z))<1.;
        }));
}

TEST_CASE("battle worker holds a completed strike until its turn reaches impact" * doctest::test_suite("full")) {
    const auto& plan=plan42();
    Play play(plan,nullptr);
    const auto sites=battle::locateAll(plan);
    REQUIRE(sites.size()==5);
    Workers worker(1);
    battle::Field field(plan,sites[1],&worker,2.);
    const glm::dvec3 eye(0,200,0);
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(30);
    const auto drain=[&] {
        while (worker.busy() && std::chrono::steady_clock::now()<deadline)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        REQUIRE(worker.busy()==0);
    };
    for (int i=0;i<19;++i) field.update(play,eye,.1f);
    CHECK(worker.busy()==0);
    // Inspect the opening during the stagger delay, without starting the attack.
    std::vector<battle::MapUnit> markers;
    field.mapUnits({},markers);
    drain();
    markers.clear();
    REQUIRE(field.mapUnits({},markers));
    CHECK_FALSE(markers.empty());
    CHECK(play.detonations().empty());
    field.update(play,eye,.1f);
    drain();
    field.update(play,eye,.1f);
    drain();
    for (int i=0;i<150;++i) field.update(play,eye,.1f);
    for (int i=0;i<40;++i) field.update(play,eye,0.f);
    CHECK(play.detonations().empty());
    for (int i=0;i<15;++i) field.update(play,eye,.1f);
    REQUIRE(play.detonations().size()==1);
    CHECK(play.detonations()[0].heavy);
    CHECK(play.colliderCells()==0);
    const auto at=play.detonations()[0].at;
    CHECK(glm::distance(glm::dvec2(at.x,at.z),sites[1].centre)<1.);
    drain();
    for (int i=0;i<10;++i) field.update(play,eye,0.f);
    CHECK(play.detonations().size()==1);
}

TEST_CASE("a finished engagement retires cleanly and launches a fresh seed in another town" * doctest::test_suite("full")) {
    const auto& plan=plan42();
    auto sites=battle::locateAll(plan);
    REQUIRE(sites.size()==5);
    const auto old=sites.front();
    sites[0].opening.warmup=100000; // Stop at Battle's actual result.
    Play play(plan,nullptr);
    battle::Campaign campaign(plan,sites);
    campaign.stage(play,0.,true);
    const auto at=glm::dvec3(old.centre.x,plan.island().ground(old.centre)+10.,old.centre.y);
    campaign.update(play,at,0.f,false);
    CHECK(campaign.sites().size()==5);
    const auto before=campaign.miniUnits(old.centre).size();
    auto& contacts=play.forces();
    const auto key=battle::key(old.opening.seed,1,1,1);
    battle::Person target{battle::Kind::Infantry,at,0,1,0,false,key};
    contacts.add(target);
    contacts.hit(key,weapons::spec(weapons::Id::Machine),false);
    REQUIRE(contacts.health(key)<1.f);
    campaign.update(play,at,.01f,false);
    REQUIRE(campaign.sites().size()==4);
    CHECK(contacts.health(key)==1.f);
    CHECK(contacts.takeLosses(old.opening.seed).empty());
    CHECK(campaign.miniUnits(old.centre).size()<before);
    for (const auto& live:campaign.sites()) CHECK(live.opening.seed!=old.opening.seed);
    const auto start=std::chrono::steady_clock::now();
    while (campaign.sites().size()<5 && std::chrono::steady_clock::now()-start<std::chrono::seconds(60)) {
        std::this_thread::sleep_for(std::chrono::milliseconds(8));
        campaign.update(play,{300000.,0.,300000.},.01f,false);
    }
    REQUIRE(campaign.sites().size()==5);
    const auto& fresh=campaign.sites().front();
    MESSAGE("New seed ",fresh.opening.seed,", turn ",fresh.opening.contact,", moved ",glm::distance(old.centre,fresh.centre)," m");
    CHECK(fresh.opening.seed>0);
    CHECK(fresh.opening.seed<16384);
    CHECK(fresh.fields==old.fields);
    CHECK(fresh.staff==old.staff);
    for (const auto& site:sites) {
        CHECK(site.opening.seed!=fresh.opening.seed);
        CHECK(glm::distance(fresh.centre,site.centre)>600.);
    }
    for (std::size_t i=1;i<sites.size();++i)
        CHECK(campaign.sites()[i].opening.seed==sites[i].opening.seed);
    REQUIRE(campaign.first().site()->opening.seed==fresh.opening.seed);
    const auto& mini=campaign.miniUnits(fresh.centre);
    CHECK(std::any_of(mini.begin(),mini.end(),[&](const auto& u){return u.inRange(fresh.centre,1500.);}));
    campaign.update(play,{fresh.centre.x,0.,fresh.centre.y},.05f,false);
    CHECK_FALSE(campaign.first().soldiers().empty());
}

TEST_CASE("battle: the default streamed game has opposing bases and active nearby fronts") {
    const auto& plan=planOf(town::startRegion(42));
    const auto start=plan.startCentre();
    CHECK(std::count_if(plan.airfields().begin(),plan.airfields().end(),[&](const auto& a){
        return a.military && glm::distance(start,a.centre)<30000.;
    })>=2);
    const auto sites=battle::locateAll(plan);
    REQUIRE(sites.size()==5);
    REQUIRE(std::any_of(sites.begin(),sites.end(),[&](const auto& s){
        return glm::distance(start,s.centre)<42000.;
    }));
    Play play(plan,nullptr);
    battle::Field field(plan,sites.front(),nullptr,0.);
    const auto at=sites.front().centre;
    const glm::dvec3 eye(at.x,plan.island().ground(at)+5.,at.y);
    bool people=false,hardware=false,fire=false,incoming=false;
    for (int step=0;step<710;++step) {
        field.update(play,eye,.1f);
        people|=!field.soldiers().empty();
        hardware|=!field.hardware().empty();
        fire|=!field.gunfire().empty();
        std::vector<weapons::Draw> rounds;
        field.incoming(rounds,eye);
        incoming|=!rounds.empty();
    }
    CHECK(people);
    CHECK(hardware);
    CHECK(fire);
    CHECK(incoming);
    CHECK_FALSE(play.detonations().empty());
}
