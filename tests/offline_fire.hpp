#pragma once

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
    CHECK(after.clock.steps==334);
    CHECK(after.clock.seconds==67.);
    CHECK(after.clock.daylight==802.);
}
