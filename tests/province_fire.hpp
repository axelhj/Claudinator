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
    auto away=burn;
    std::vector<saves::Cell> homeCells,awayCells;
    REQUIRE(fire::History::recover(frame,frame.id,burn,homeCells,680.,&source));
    REQUIRE(fire::History::recover(distant.frame(),frame.id,away,awayCells,680.,&distant));
    const bool same=saves::encode(burn)==saves::encode(away);
    CHECK(same);
    REQUIRE(homeCells.size()==awayCells.size());
    for (std::size_t i=0;i<homeCells.size();++i)
        CHECK(bool(saves::encode(homeCells[i])==saves::encode(awayCells[i])));
}
