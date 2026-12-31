#pragma once

#include "gen/forest.hpp"
#include "gen/colliders.hpp"
#include "gen/vegetation.hpp"
#include <bit>

// Exercise the real load path, including the SQLite transaction, ignition
// search on the seed's largest jungle town and the first visit to a scar.
TEST_CASE("damage recovery: five hours away from a dense jungle fire" * doctest::test_suite("benchmark")) {
    Folder folder;
    const auto frame=town::province::startingArea(town::planet(42)[town::kJungleRegion]);
    const town::Plan plan(frame);
    const auto location=saves::location(folder.path,plan);
    saves::Snapshot saved;
    saved.clock={14400,713.,120.};
    auto& r=saved.region;
    r.fireTime=60.;
    r.fireSavedAt=1.;
    for (int i=0;i<80 && r.embers.empty();++i) {
        const auto p=plan.startCentre()+glm::dvec2(12350.+i*317.,-8260.-i*129.);
        if (gen::canopyAt(plan,p).density<.8f) continue;
        const auto c=grid::cellAt(p.x,p.y);
        auto fuel=gen::fireRoots(gen::plantCell(plan,c,1));
        if (fuel.size()<380) continue;
        for (const auto& t:fuel)
            if (!t.shrub() && t.crown>=2.f && glm::length(glm::vec2(t.base.x,t.base.z)-128.f)<=18.f)
                r.embers.push_back({{c,t},r.fireTime});
    }
    REQUIRE_FALSE(r.embers.empty());
    const auto first=r.embers.front().tree.at();
    REQUIRE(saves::write(location,saved,true));
    Play play(plan,nullptr);
    battle::Campaign campaign(plan,{});
    const auto start=std::chrono::steady_clock::now();
    WorldSave save(folder.path,plan,play,campaign);
    auto& fires=play.fires();
    auto records=fires.takeUpdates();
    const auto seconds=std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();
    REQUIRE(save.loaded());
    REQUIRE_FALSE(WorldSave::advancing());
    CHECK(play.time()==120.);
    CHECK(save.daylight()==713.);
    CHECK(fires.embers().empty());
    std::size_t patches=0,individuals=0;
    double reach=0.;
    std::size_t archive=0;
    fire::Snapshot sample;
    for (const auto& cell:records) {
        saves::Cell record;
        record.damage=*cell;
        archive+=saves::encode(record).size();
        individuals+=cell->trees.size()+cell->uprooted.size();
        patches+=std::popcount(cell->burntPatches);
        if (!sample && std::popcount(cell->burntPatches)>32 && cell->trees.empty() && cell->uprooted.empty()) sample=cell;
        for (unsigned i=0;i<64;++i) if ((cell->burntPatches>>i)&1u) {
            const auto p=grid::cellOrigin(cell->coord)+glm::dvec2(i%8+.5,i/8+.5)*32.;
            reach=std::max(reach,glm::distance(p,glm::dvec2(first.x,first.z)));
        }
    }
    MESSAGE("Offline recovery in " << seconds << " s, " << records.size() << " cells, " << patches
        << " patches, " << individuals << " individual roots, " << reach << " m, " << archive << " bytes");
    CHECK(reach<=6500.);
    REQUIRE(sample);
    const auto cell=sample->coord;
    const auto roots=gen::fireRoots(gen::plantCell(plan,cell,1));
    std::size_t count=0;
    for (auto& t:roots) if (sample->scorched(t.base)) ++count;
    REQUIRE(count>0);
    fires.load(cell,roots);
    auto* damage=fires.changes(cell);
    REQUIRE(damage);
    CHECK(damage->burntPatches==0);
    CHECK(damage->trees.size()+damage->uprooted.size()==count);
    CHECK(fires.seconds()-damage->charredAt>3.*86400.);
    save.tick(0.,713.);
    REQUIRE(save.flush());
    saves::Snapshot after;
    REQUIRE(saves::read(location,after)==saves::Result::Loaded);
    CHECK_FALSE(after.region.burningNow());
    auto found=std::find_if(after.cells.begin(),after.cells.end(),[&](auto& c){return c.damage.coord==cell;});
    REQUIRE(found!=after.cells.end());
    CHECK(found->damage.trees.size()==damage->trees.size());
    CHECK(found->damage.uprooted.size()==damage->uprooted.size());
}
