#pragma once

#include "fire_history.hpp"
#include "gen/vegetation.hpp"
#include "gen/colliders.hpp"
#include "province_survey.hpp"
#include "plan.hpp"
#include <doctest.h>

TEST_CASE("fire history: offline fire follows the saved forest when restarting in another province") {
    const auto frame=town::province::startingArea(town::planet(42)[town::kJungleRegion]);
    const town::Plan source(frame);
    const town::Plan distant(town::province::around(frame,town::province::centre({15,0})));
    const auto at=source.startCentre();
    auto cell=grid::cellAt(at.x,at.y);
    saves::Region burn;
    burn.fireTime=2.;
    burn.fireSavedAt=500.;
    for (int i=0;i<36 && burn.embers.empty();++i) {
        const grid::CellCoord c{cell.x+i%6-3,cell.z+i/6-3};
        auto roots=gen::fireRoots(gen::plantCell(source,c,1));
        if (roots.size()<10) continue;
        for (const auto& t:roots) {
            if (t.shrub() || t.crown<1.6f) continue;
            burn.embers.push_back({{c,t},burn.fireTime});
            if (burn.embers.size()>=4) break;
        }
    }
    REQUIRE_FALSE(burn.embers.empty());

    // Start the game on a different continent. A burnt fence in a nearby
    // cell outside the saved grove must survive a newly arriving front.
    Folder folder;
    auto foreign=saves::location(folder.path,source);
    auto local=foreign;
    local.region=0;
    saves::Snapshot saved;
    saved.region=burn;
    const auto ignition=burn.embers.front().tree.cell;
    auto& fence=saved.cells.emplace_back().damage;
    fence.coord={ignition.x+4,ignition.z-1};
    fence.burntFences.push_back({18,9});
    saved.cells.emplace_back().damage.coord={ignition.x+4000,ignition.z};
    REQUIRE(saves::write(foreign,saved,true));
    auto patches=saves::otherFires(local);
    REQUIRE(patches.size()==1);
    auto& patch=patches[0];
    CHECK(patch.cells.size()==2);
    const auto elsewhere=town::province::around(town::planet(42)[0],{0,0});
    REQUIRE(fire::History::recover(elsewhere,patch.id,patch.region,patch.cells,680.));
    auto away=burn;
    std::vector<saves::Cell> homeCells,awayCells;
    REQUIRE(fire::History::recover(frame,frame.id,burn,homeCells,680.,&source));
    REQUIRE(fire::History::recover(distant.frame(),frame.id,away,awayCells,680.,&distant));
    const bool same=saves::encode(burn)==saves::encode(away);
    CHECK(same);
    CHECK(bool(saves::encode(patch.region)==saves::encode(burn)));
    CHECK(patch.cells.size()==homeCells.size()+1);
    const auto it=std::find_if(patch.cells.begin(),patch.cells.end(),[&](const auto& cell) {
        return cell.damage.coord==saved.cells.front().damage.coord;
    });
    REQUIRE(it!=patch.cells.end());
    CHECK(it->damage.burntFence({18,9}));
    REQUIRE(homeCells.size()==awayCells.size());
    for (std::size_t i=0;i<homeCells.size();++i)
        CHECK(bool(saves::encode(homeCells[i])==saves::encode(awayCells[i])));
}

TEST_CASE("fire history: living abroad does not stop a front at an unvisited grove") {
    const auto frame=town::province::startingArea(town::planet(42)[town::kJungleRegion]);
    const town::Plan source(frame);
    const auto at=source.startCentre();
    auto cell=grid::cellAt(at.x,at.y);
    saves::Patch patch;
    patch.id=frame.id;
    auto& burn=patch.region;
    burn.fireTime=2.;
    burn.fireSavedAt=500.;
    // Choose a real tree whose crown can ignite a tree in the next 256 m cell.
    for (int i=0;i<36 && burn.embers.empty();++i) {
        const grid::CellCoord c{cell.x+i%6-3,cell.z+i/6-3},east{c.x+1,c.z};
        auto roots=gen::fireRoots(gen::plantCell(source,c,1));
        if (roots.size()<10) continue;
        const auto next=gen::fireRoots(gen::plantCell(source,east,1));
        for (const auto& t:roots) {
            if (t.shrub() || t.base.x<grid::kCellSize-10.) continue;
            const fire::Tree tree{c,t};
            if (std::none_of(next.begin(),next.end(),[&](const auto& target) {
                return !target.shrub() && fire::transfers(tree,{east,target},fire::Transfer::Crown,&source.island());
            })) continue;
            burn.embers.push_back({tree,burn.fireTime});
            break;
        }
    }
    REQUIRE(burn.embers.size()==1);
    auto offline=burn;
    std::vector<saves::Cell> saved;
    REQUIRE(fire::History::recover(frame,frame.id,offline,saved,560.,&source));
    REQUIRE(saved.size()>=2);
    const auto elsewhere=town::province::around(town::planet(42)[0],{0,0});
    fire::History live(elsewhere);
    live.resume({std::move(patch)});
    fire::Scene scene;
    live.tick(60.,{},scene);
    live.finish(scene);
    REQUIRE_FALSE(live.report().limited);
    CHECK(live.report().spots>0);
    saves::Snapshot out;
    live.capture(out,scene);
    REQUIRE(out.away.size()==1);
    const auto& current=out.away.front();
    offline.fireSavedAt=0.;
    CHECK(bool(saves::encode(current.region)==saves::encode(offline)));
    CHECK(current.cells.size()==saved.size());
}
