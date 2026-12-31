#pragma once

#include "damage_index.hpp"

TEST_CASE("damage budget adapts to measured object throughput") {
    saves::DamageBudget budget;
    CHECK(budget.limit==1'000'000);
    budget.measure(100'000,.4);
    CHECK(budget.limit==1'000'000);
    budget.measure(2'000'000,1.);
    CHECK(budget.limit==3'500'000);
    budget.measure(2'000'000,.5);
    CHECK(budget.limit==7'000'000);
    budget.measure(0,0.);
    CHECK(budget.limit==7'000'000);
}

TEST_CASE("damage index: nearest cells survive and sleeping damage returns without loss") {
    Folder folder;
    const auto frame=town::planet(42)[0];
    const town::Plan plan(town::province::around(frame,town::province::centre({-39,38})));
    const auto location=saves::location(folder.path,plan);
    const grid::CellCoord a{-39936,38912},b{a.x+90,a.z-90};
    const auto centre=[](auto c){return grid::cellOrigin(c)+grid::kCellSize*.5;};
    saves::Snapshot saved;
    saved.region.fireTime=103.;
    saved.region.fireSavedAt=1.;
    saved.cells.emplace_back().damage.coord=b;
    auto& d=saved.cells.front().damage;
    d.charTree({{132,14,54},.5f,6.f,1.f,12.f},85.);
    auto& near=saved.cells.emplace_back().damage;
    near.coord=a;
    near.burntFences.push_back({2,3});
    REQUIRE(saves::write(location,saved,true));
    {
        Play play(plan,nullptr);
        battle::Campaign campaign(plan,{});
        WorldSave save(folder.path,plan,play,campaign,saves::Read::World,centre(a),{1});
        REQUIRE(save.loaded());
        auto& fires=play.fires();
        REQUIRE(fires.changes(a));
        CHECK(fires.changes(a)->burntFence({2,3}));
        CHECK_FALSE(fires.changes(b));
        CHECK(fires.takeUpdates().size()==1);
        CHECK(fires.seconds()>3.*86400.);
        save.visit(centre(b));
        CHECK_FALSE(fires.changes(a));
        REQUIRE(fires.changes(b));
        CHECK(fires.changes(b)->charredAt==85.);
        REQUIRE(fires.changes(b)->trees.size()==1);
        auto changes=fires.takeUpdates();
        REQUIRE(changes.size()==2);
        for (const auto& cell:changes) CHECK(cell->unloaded==(cell->coord==a));
        fires.breakDisplay(b,1);
        save.visit(centre(a));
        REQUIRE(fires.changes(b)); // latest edit is still unsaved
        REQUIRE(fires.changes(a));
        CHECK(fires.changes(a)->burntFence({2,3}));
        save.tick(0.,512.);
        REQUIRE(save.flush());
        save.visit(centre(a));
        CHECK_FALSE(fires.changes(b));
        save.visit(centre(b));
        REQUIRE(fires.changes(b));
        CHECK(fires.changes(b)->showroomGlass==2);
        CHECK(fires.changes(b)->trees.size()==1);
    }
    saves::Snapshot after;
    REQUIRE(saves::read(location,after)==saves::Result::Loaded);
    CHECK(after.cells.size()==2);
}

TEST_CASE("damage index: a full budget cannot hide a nearby scar on either side of the origin") {
    Folder folder;
    const auto location=saves::Location{folder.path/"next.sqlite3",42,124,3,7};
    const grid::CellCoord centre{-1,-1};
    const auto eye=grid::cellOrigin(centre)+grid::kCellSize*.5;
    saves::Snapshot saved;
    saves::DamageIndex cold;
    for (int x:{-21,-20,-1,18,19}) {
        const grid::CellCoord c{x,-1};
        cold.park(c);
        auto& d=saved.cells.emplace_back().damage;
        d.coord=c;
        d.charredAt=12.;
        d.burntPatches=16;
    }
    REQUIRE(saves::write(location,saved,true));
    saves::DamageIndex index;
    index.focus=eye;
    index.budget.limit=1;
    saves::Snapshot copy;
    REQUIRE(saves::read(location,copy,saves::Read::World,&index)==saves::Result::Loaded);
    auto expected=cold.nearby(eye);
    REQUIRE(expected.size()==5);
    REQUIRE(copy.cells.size()==expected.size());
    for (std::size_t i=0;i<expected.size();++i) {
        CHECK(copy.cells[i].damage.coord==expected[i]);
        CHECK(copy.cells[i].damage.burntPatches==16);
    }
    CHECK_FALSE(index.sleeping());
}

TEST_CASE("damage index: active fires keep earlier damage ahead across negative cell coordinates") {
    Folder folder;
    const auto location=saves::Location{folder.path/"fire.sqlite3",42,124,3,7};
    const grid::CellCoord ignition{-1,-65};
    saves::Snapshot saved;
    auto& r=saved.region;
    r.embers.push_back({{ignition,{{.2f,15,2},1.f,12.f,2.f,25.f}},0.});
    for (auto c:{grid::CellCoord{157,222},grid::CellCoord{-64,-64},grid::CellCoord{10,-140},grid::CellCoord{512,120}}) {
        auto& d=saved.cells.emplace_back().damage;
        d.coord=c;
        d.showroomGlass=1;
    }
    REQUIRE(saves::write(location,saved,true));
    saves::DamageIndex index;
    index.focus=grid::cellOrigin({157,222});
    index.budget.limit=1;
    saves::Snapshot copy;
    REQUIRE(saves::read(location,copy,saves::Read::World,&index)==saves::Result::Loaded);
    REQUIRE(copy.cells.size()==3);
    CHECK(index.count()==3);
    CHECK(index.nearby(grid::cellOrigin(ignition)).empty());
    auto far=index.nearby(grid::cellOrigin({512,120}));
    REQUIRE(far.size()==1);
    CHECK(far[0]==grid::CellCoord{512,120});
}
