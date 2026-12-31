#pragma once

#include "fences.hpp"

TEST_CASE("sleeping fence fires age on capture and retire a reloaded panel on wake") {
    Fixture f;
    phys::World world;
    phys::Fences fences(world);
    gen::FencePanel panel;
    panel.a={4,0,4};
    panel.b={6,0,4};
    const auto o=grid::cellOrigin(remote);
    fences.add(remote,{panel});
    fences.ignite({o.x+5.,.5,o.y+4.},1.f);
    fences.remove(remote);
    f.history.tick(0.,{},f.scene,&fences);
    f.scene.update(6.,{},f.fx,f.sources);
    const auto partial=f.checkpoint();
    REQUIRE(partial.region.burning.size()==1);
    CHECK(partial.region.burning.front().age==6.f);
    f.scene.update(13.,{},f.fx,f.sources);
    CHECK(f.checkpoint().region.burning.empty());
    REQUIRE(f.scene.changes(remote));
    CHECK(f.scene.changes(remote)->burntFence(panel.midpoint()));
    fences.add(remote,{panel});
    f.history.tick(1.,o,f.scene,&fences);
    CHECK(fences.count()==0);
}

TEST_CASE("an offline shed cook-off lights nearby vegetation without the live effects loop") {
    gen::Placement shed;
    shed.type=gen::BuildingType::Shed;
    shed.lot={{-25,-24},{25,24}};
    shed.centre={40,81};
    shed.forward={0,1};
    shed.base=32;
    shed.footing=31;
    for (shed.seed=1;shed.seed<160;++shed.seed) {
        shed.footprint=gen::footprintOf(shed.model());
        const auto b=fire::ignite(shed,remote,{},0.,false);
        if (!b.bottleDelay) continue;
        Fixture f;
        const auto at=b.world(b.bottle);
        const auto q=glm::dvec2(at.x,at.z)-grid::cellOrigin(remote);
        f.scene.light(shed,remote,at);
        f.history.restore({{remote,{tree(float(q.x)+2.f,float(q.y))}}});
        f.pass(0.);
        f.pass(b.bottleDelay+60.);
        auto snap=f.checkpoint();
        REQUIRE(snap.region.embers.size()==1);
        CHECK(snap.region.embers.front().start==b.bottleDelay);
        CHECK(f.scene.takeBottleBlasts().empty());
        return;
    }
    FAIL("no bottle among garden sheds");
}

TEST_CASE("a late spot across a cell seam leaves shrub damage after the wildfire expires") {
    saves::Region r;
    r.fireSavedAt=100.;
    r.fireTime=fire::kWildfireLife-35.;
    const auto start=r.fireTime-40.;
    std::vector<fire::Trunk> shrubs;
    for (int z=10;z<240;z+=20) {
        const fire::Tree source{remote,tree(252,z)};
        const fire::Trunk shrub{{4.f,32.f,float(z)},.55f,0.f,.286f,.9f};
        if (!fire::transfers(source,{across,shrub},fire::Transfer::Spot,nullptr)) continue;
        r.embers.push_back({source,start,1,unsigned(start)});
        shrubs.push_back(shrub);
    }
    REQUIRE_FALSE(shrubs.empty());
    r.stands.push_back({across,shrubs});
    std::vector<saves::Cell> cells;
    REQUIRE(fire::History::recover(charts.front(),0,r,cells,160.));
    const auto dest=std::find_if(cells.begin(),cells.end(),[](auto& c){return c.damage.coord==across;});
    REQUIRE(dest!=cells.end());
    for (const auto& t:shrubs) CHECK(dest->damage.missing(t.base));
    CHECK(r.embers.empty());
}
