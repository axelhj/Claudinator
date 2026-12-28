#include "battle_host.hpp"
#include "battlefield.hpp"
#include "play.hpp"
#include "battle_site.hpp"
#include "gen/cell.hpp"
#include "shared_plan.hpp"

#include <doctest.h>
#include <algorithm>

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
        return damage && damage->stage==fire::Stage::Rubble;
    }));
    CHECK_FALSE(play.particles().empty());
}
