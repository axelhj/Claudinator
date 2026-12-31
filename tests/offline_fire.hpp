#pragma once

#include "province_survey.hpp"
#include "damage_index_checks.hpp"
#include "forest_recovery.hpp"

TEST_CASE("world save: offline forest damage catches up once without advancing the player or day clock") {
    Folder folder;
    const auto& plan=plan42();
    auto location=saves::location(folder.path,plan);
    saves::Snapshot s;
    s.clock={334,802.,67.};
    auto& r=s.region;
    r.fireTime=120.;
    r.fireSavedAt=1.;
    r.summer=false;
    const grid::CellCoord cell{7,15};
    for (int i=0;i<8;++i) {
        const fire::Trunk t{{120,12,float(44+18*i)},.45f,4,.9f,12};
        r.embers.push_back({{cell,t},r.fireTime});
    }
    r.stands.push_back({cell,{{{128,12,44},.45f,4,.9f,12}}});
    r.burning.push_back({cell,4,{11,15},{},3,12});
    s.hasCampaign=false;
    REQUIRE(saves::write(location,s,true));
    {
        Play play(plan,nullptr);
        battle::Campaign campaign(plan,{});
        WorldSave save(folder.path,plan,play,campaign);
        REQUIRE(save.loaded());
        CHECK(save.daylight()==802.);
        CHECK(play.time()==67.);
        REQUIRE(play.fires().changes(cell));
        CHECK(play.fires().changes(cell)->trees.size()==8);
        CHECK(play.fires().changes(cell)->charredAt==120.+fire::kSnagAge);
        CHECK(play.fires().seconds()-play.fires().changes(cell)->charredAt>3.*86400.);
        CHECK(play.fires().changes(cell)->burntFence({11,15}));
        CHECK(play.fires().embers().empty());
        save.tick(0.,802.);
        REQUIRE(save.flush());
    }
    saves::Snapshot after;
    REQUIRE(saves::read(location,after)==saves::Result::Loaded);
    CHECK_FALSE(after.region.burningNow());
    REQUIRE(after.cells.size()==1);
    CHECK(after.cells[0].damage.trees.size()==8);
    CHECK(after.cells[0].damage.charredAt==120.+fire::kSnagAge);
    CHECK(after.region.fireSavedAt>0.);
    CHECK(after.clock.steps==334);
    CHECK(after.clock.seconds==67.);
    CHECK(after.clock.daylight==802.);
}

TEST_CASE("world save: remote catch-up completing during autosave also survives immediate exit") {
    Folder folder;
    const auto& home=plan42();
    auto away=saves::location(folder.path,home);
    away.region=3;
    saves::Snapshot saved;
    saved.region.fireTime=300.;
    saved.region.fireSavedAt=1.;
    saved.region.burning.push_back({{8,5},4,{11,15},{},3,12});
    REQUIRE(saves::write(away,saved,true));
    {
        Play play(home,nullptr);
        battle::Campaign campaign(home,{});
        WorldSave save(folder.path,home,play,campaign);
        // Start the neighbour read and snapshot the running world before
        // the worker returns the newly burnt panel.
        save.tick(30.,812.);
        REQUIRE(save.flush());
    }
    saves::Snapshot after;
    REQUIRE(saves::read(away,after)==saves::Result::Loaded);
    CHECK_FALSE(after.region.burningNow());
    REQUIRE(after.cells.size()==1);
    CHECK(after.cells.front().damage.burntFence({11,15}));
    CHECK(after.clock.daylight==812.);
}

namespace save_window {
inline void exercise(unsigned count,unsigned trees) {
    Folder folder;
    const auto frame=town::planet(42)[0];
    const town::Plan a(town::province::around(frame,town::province::centre({38,38})));
    const town::Plan b(town::province::around(frame,town::province::centre({39,38})));
    const auto here=saves::location(folder.path,a),there=saves::location(folder.path,b);
    REQUIRE(here.window!=there.window);
    REQUIRE(here.fingerprint==there.fingerprint);
    const grid::CellCoord at{38760,38812};
    {
        saves::Snapshot saved;
        saved.region.battles.nextSeed=251;
        saved.clock={1000,712.,250.};
        saved.record.total=3'200'000;
        for (unsigned i=0;i<count;++i) {
            auto& d=saved.cells.emplace_back().damage;
            d.coord={at.x-int(i%128),at.z-int(i/128)};
            for (unsigned t=0;t<trees;++t)
                d.trees.push_back({{float(t%16)*12,35.f,float(t/16)*12},.8f,6.f,3.f,10.f});
        }
        REQUIRE(saves::write(there,saved,true));
        saved.cells.clear();
        saved.region.battles.nextSeed=419;
        REQUIRE(saves::write(here,saved,false));
    }
    using Clock=std::chrono::steady_clock;
    const auto duration=[](auto start){return std::chrono::duration<double,std::milli>(Clock::now()-start).count();};
    Play before(a,nullptr),after(b,nullptr);
    battle::Campaign first(a,{}),second(b,{});
    auto start=Clock::now();
    const auto focus=grid::cellOrigin(at)+grid::kCellSize*.5;
    WorldSave prior(folder.path,a,before,first,saves::Read::World,focus);
    REQUIRE(prior.loaded());
    REQUIRE(first.checkpoint().nextSeed==419);
    auto updates=before.fires().takeUpdates();
    const auto loaded=updates.size();
    CHECK(loaded<=count);
    CHECK(loaded>=std::min<std::size_t>(count,saves::DamageBudget::minimum/trees));
    updates.clear();
    auto open=duration(start);
    prior.tick(0.,712.);
    before.fires().breakDisplay(at,1);
    start=Clock::now();
    WorldSave arrival(folder.path,b,after,second,saves::Read::CampaignOnly,focus);
    CHECK(second.checkpoint().nextSeed==251);
    CHECK_FALSE(after.fires().changes(at));
    auto campaign=duration(start);
    start=Clock::now();
    arrival.handoff(prior);
    REQUIRE(after.fires().changes(at));
    CHECK(after.fires().changes(at)->showroomGlass==2);
    CHECK(after.fires().changes(at)->trees.size()==trees);
    CHECK(after.fires().takeUpdates().size()==loaded);
    CHECK(after.policeRecord().history().total==3'200'000);
    CHECK(after.time()==250.);
    CHECK(arrival.daylight()==712.);
    auto handoff=duration(start);
    if (count>16) MESSAGE(loaded << " cells, " << loaded*trees << " trees: " << open
        << " ms indexed read and publish, " << campaign << " ms campaign, " << handoff << " ms through live handoff");
    arrival.tick(0.,730.);
    REQUIRE(arrival.flush());
    saves::Snapshot check;
    REQUIRE(saves::read(here,check,saves::Read::CampaignOnly)==saves::Result::Loaded);
    CHECK(check.region.battles.nextSeed==419);
    CHECK(check.cells.empty());
    REQUIRE(saves::read(there,check,saves::Read::CampaignOnly)==saves::Result::Loaded);
    CHECK(check.region.battles.nextSeed==251);
}
}

TEST_CASE("world save: same-chart teleport loads only the campaign and inherits live damage") {
    save_window::exercise(16,3);
}

TEST_CASE("world save: time a same-chart jump after a large wildfire" * doctest::test_suite("benchmark")) {
    save_window::exercise(8192,256);
}

TEST_CASE("world save: a crossing sees newly settled damage before the next autosave") {
    Folder folder;
    auto charts=town::planet(42);
    const town::Plan a(town::province::around(charts[0],town::province::centre({38,38})));
    const town::Plan b(town::province::around(charts[1],town::province::centre({-38,38})));
    const grid::CellCoord at{-38760,38812};
    const auto location=saves::location(folder.path,b);
    saves::Snapshot saved;
    saved.region.fireTime=300.;
    saved.region.burning.push_back({at,4,{11,15},{},3,12});
    REQUIRE(saves::write(location,saved,true));
    Play before(a,nullptr),after(b,nullptr);
    battle::Campaign first(a,{}),second(b,{});
    WorldSave prior(folder.path,a,before,first);
    prior.tick(0.,512.);
    REQUIRE(prior.flush());
    // Start the minute pass just after an autosave. The fire has not
    // appeared in any of the player's loaded cells.
    prior.tick(30.,542.);
    prior.tick(30.,572.);
    auto status=prior.prepareCrossing();
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(10);
    while (status==WorldSave::Crossing::Waiting && std::chrono::steady_clock::now()<deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
        prior.tick(0.,572.,true);
        status=prior.prepareCrossing();
    }
    REQUIRE(status==WorldSave::Crossing::Ready);
    WorldSave arrival(folder.path,b,after,second);
    REQUIRE(prior.flush());
    const auto* damage=after.fires().changes(at);
    REQUIRE(damage);
    CHECK(damage->burntFence({11,15}));
    CHECK(after.fires().seconds()==360.);
}
