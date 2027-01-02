#pragma once

#include "gen/cell.hpp"
#include "province_survey.hpp"
#include "plan.hpp"

#include <doctest.h>

inline void checkOffshoreClusters(const town::Plan& plan) {
    namespace pv=town::province;
    const auto& land=plan.island();
    const auto& group=land.islets();
    MESSAGE("streamed islets ",group.all().size(),", landings ",group.docks().size());
    REQUIRE(group.all().size()>=15);
    REQUIRE_FALSE(group.docks().empty());
    for (const auto& island:group.all()) {
        CHECK(island.chain>0);
        CHECK(land.shore(island.centre)>0.);
        CHECK(land.ground(island.centre)>0.);
        bool local=false;
        for (const auto& h:plan.harbours()) {
            const double distance=glm::distance(h.shore,island.centre);
            CHECK(distance>=3000.+island.radius());
            if (pv::cell(h.shore)==pv::cell(island.centre) && distance+island.radius()<=7000.) local=true;
        }
        CHECK(local);
    }

    // Reload just the province that supplied a dock. Other ports and
    // their islands leave the window, but the same cottage must remain.
    const auto& dock=group.docks().back();
    const auto key=pv::cell(dock.house);
    const town::Plan local(pv::around(plan.frame(),pv::centre(key)));
    const auto& loaded=local.island().islets();
    std::size_t next=0;
    for (const auto& island:group.all()) {
        if (pv::cell(island.centre)!=key) continue;
        REQUIRE(next<loaded.all().size());
        CHECK(loaded.all()[next].centre==island.centre);
        CHECK(loaded.all()[next].chain==island.chain);
        ++next;
    }
    CHECK(loaded.all().size()==next);
    CHECK(std::any_of(loaded.docks().begin(),loaded.docks().end(),[&](const auto& site) {
        return site.seed==dock.seed && site.pier==dock.pier;
    }));
    CHECK(local.island().ground(dock.berth())< -1.);
    const auto houses=gen::planCell(local,grid::cellAt(dock.house.x,dock.house.y));
    CHECK(std::any_of(houses.begin(),houses.end(),[&](const auto& h) {
        return h.cottage && h.seed==dock.seed && h.footing>0.f;
    }));
}
