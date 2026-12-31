#pragma once

TEST_CASE("fire history: spread stays bounded at the eight metre forest pitch") {
    for (float crown:{.9f,2.4f,3.8f,5.f}) {
        Fixture f;
        Rng random(4399);
        for (int j=-1;j<=1;++j) for (int i=-1;i<=1;++i) {
            std::vector<fire::Trunk> roots;
            for (int x=4;x<256;x+=8) for (int z=4;z<256;z+=8) {
                auto p=tree(x+random.uniform(-2.f,2.f),z+random.uniform(-2.f,2.f));
                p.crown=crown;
                if (!i && !j && x==124 && z==124) {
                    p.base={124,32,124};
                    f.scene.light({{},p});
                }
                roots.push_back(p);
            }
            f.scene.load({i,j},std::move(roots));
        }
        double down=0,up=0,reach=0;
        for (int t=1;t<=180;++t) {
            f.pass(1.);
            for (const auto& e:f.scene.embers()) {
                const auto p=e.tree.at()-glm::dvec3(124.,32.,124.);
                const auto along=.93*p.x+.36*p.z;
                down=std::max(down,along);
                up=std::max(up,-along);
                reach=std::max(reach,glm::length(p));
            }
        }
        CAPTURE(crown);
        CHECK(reach>25.);
        CHECK(reach<65.);
        CHECK(down>up);
        CHECK(f.scene.embers().size()<125);
    }
}

TEST_CASE("fire history: the same deadline follows burning crowns across cell seams") {
    Fixture f;
    f.scene.summer=false;
    for (int i=0;i<16;++i) {
        std::vector<fire::Trunk> roots;
        for (int x=4;x<256;x+=8) for (int z=16;z<=19;++z) {
            auto p=tree(float(x),float(z));
            p.crown=3.5f;
            roots.push_back(p);
        }
        f.scene.load({i,0},roots);
        if (!i) f.scene.light({{},roots.front()});
    }
    const double limit=fire::kWildfireLife;
    double furthest=0;
    while (f.scene.seconds()<limit-1.) {
        f.pass(std::min(10.,limit-1.-f.scene.seconds()));
        for (const auto& e:f.scene.embers()) {
            furthest=std::max(furthest,e.tree.at().x);
            REQUIRE(e.start-e.inheritedSeconds==0.);
        }
    }
    MESSAGE("Last crown in continuous forest ",furthest," m from start");
    CHECK(furthest>3000.);
    CHECK(furthest<3850.);
    REQUIRE_FALSE(f.scene.embers().empty());
    f.scene.light({{},tree(8,128)});
    f.pass(1.);
    REQUIRE(f.scene.embers().size()==1);
    CHECK(f.scene.embers().front().inheritedSeconds==0);
    CHECK(f.scene.embers().front().start==limit-1.);
    f.pass(fire::kEmberLife);
    CHECK(f.scene.embers().empty());
}

TEST_CASE("fire history: a saved remote front cannot renew itself by jumping a cell boundary") {
    Fixture f;
    saves::Patch patch;
    patch.id=7;
    auto& r=patch.region;
    r.fireTime=fire::kWildfireLife-180.;
    std::vector<fire::Trunk> stand;
    for (int z=12;z<220;z+=16) {
        r.embers.push_back({{remote,tree(252,z)},r.fireTime,0,unsigned(r.fireTime)});
        for (int x=4;x<=60;x+=8) stand.push_back(tree(x,z));
    }
    r.stands.push_back({across,stand});
    REQUIRE(saves::decode(saves::encode(r),r));
    REQUIRE(r.embers.front().inheritedSeconds==unsigned(r.fireTime));
    f.history.resume({patch});
    f.pass(60.);
    CHECK(f.history.report().spots>6);
    auto snapshot=f.checkpoint();
    REQUIRE(snapshot.away.size()==1);
    const auto& saved=snapshot.away.front().region;
    REQUIRE(saved.embers.size()>r.embers.size());
    for (const auto& e:saved.embers) {
        CHECK(e.start-e.inheritedSeconds==0.);
        CHECK(e.start+e.lifetime()<=fire::kWildfireLife);
    }
    Fixture resumed;
    resumed.history.resume(std::move(snapshot.away));
    resumed.pass(60.);
    CHECK(resumed.history.report().cells>0);
    resumed.pass(60.);
    CHECK(resumed.history.report().cells==0);
    auto final=resumed.checkpoint();
    REQUIRE(final.away.size()==1);
    CHECK(final.away.front().region.embers.empty());
    CHECK(final.away.front().region.stands.empty());
    CHECK(final.away.front().region.fireTime==fire::kWildfireLife);
    REQUIRE(final.away.front().cells.size()==2);
    for (const auto& cell:final.away.front().cells) CHECK_FALSE(cell.damage.trees.empty());
}

TEST_CASE("fire history: offline minutes match a running summer front across a seam") {
    Fixture live;
    saves::Region saved;
    std::vector<fire::Trunk> next;
    for (int z=12;z<220;z+=16) {
        const auto first=tree(252,z);
        live.scene.light({remote,first});
        for (int x=4;x<=80;x+=8) next.push_back(tree(x,z));
    }
    live.scene.load(across,next);
    live.scene.unload(across);
    live.pass(0.);
    saved=live.checkpoint().region;
    auto cells=std::vector<saves::Cell>{};
    CHECK_FALSE(fire::History::recover(charts[0],0,saved,cells,12345.));
    saved.fireSavedAt=500.;
    CHECK_FALSE(fire::History::recover(charts[0],0,saved,cells,499.));
    for (int i=0;i<6;++i) live.pass(60.);
    REQUIRE(fire::History::recover(charts[0],0,saved,cells,860.));
    CHECK(saved.fireTime==360.);
    CHECK(saved.fireSavedAt==860.);
    CHECK(saved.embers.size()==live.checkpoint().region.embers.size());
    CHECK_FALSE(fire::History::recover(charts[0],0,saved,cells,860.));
    REQUIRE(cells.size()==2);
    for (const auto& c:cells) {
        const auto* d=live.scene.changes(c.damage.coord);
        REQUIRE(d);
        CHECK(c.damage.trees.size()==d->trees.size());
        for (std::size_t i=0;i<d->trees.size();++i) CHECK(c.damage.trees[i].base==d->trees[i].base);
    }
    REQUIRE(fire::History::recover(charts[0],0,saved,cells,86400.));
    CHECK_FALSE(saved.burningNow());
    CHECK(saved.stands.empty());
}

namespace offline_front {
inline void recover(int untouched,bool split=false) {
    saves::Region r;
    r.fireTime=1.;
    r.fireSavedAt=500.;
    r.summer=false;
    for (int i=0;i<16;++i) {
        auto& stand=r.stands.emplace_back();
        stand.cell={i,0};
        for (int x=4;x<256;x+=8) for (int z=16;z<=19;++z) {
            auto trunk=tree(float(x),float(z));
            trunk.crown=3.5f;
            stand.roots.push_back(trunk);
        }
    }
    r.embers.push_back({{{0,0},r.stands[0].roots[0]},r.fireTime});
    std::vector<saves::Cell> cells(untouched);
    for (int i=0;i<untouched;++i) {
        cells[i].damage.coord={i%400,i/400+100};
        cells[i].damage.burntFences.push_back({17,11});
    }
    const auto start=std::chrono::steady_clock::now();
    const double end=r.fireSavedAt+fire::kWildfireLife;
    if (split) {
        REQUIRE(fire::History::recover(charts[0],3,r,cells,r.fireSavedAt+1800.));
        REQUIRE(r.burningNow());
        REQUIRE(saves::decode(saves::encode(r),r));
    }
    REQUIRE(fire::History::recover(charts[0],3,r,cells,end));
    const auto spent=std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();
    double reach=0.;
    std::size_t snags=0;
    int fences=0;
    for (const auto& cell:cells) {
        if (cell.damage.burntFence({17,11})) ++fences;
        for (const auto& t:cell.damage.trees) {
            reach=std::max(reach,grid::cellOrigin(cell.damage.coord).x+t.base.x);
            ++snags;
        }
    }
    MESSAGE("Offline reach ",reach," m, ",snags," trees, ",fences," unaffected cells, ",spent," s");
    CHECK(fences==untouched);
    CHECK(reach>3000.);
    CHECK(reach<3850.);
    CHECK_FALSE(r.burningNow());
    CHECK(r.stands.empty());
}
}

TEST_CASE("fire history: five hours across multiple saved stands on an unloaded continent") {
    offline_front::recover(0);
    offline_front::recover(0,true);
}

TEST_CASE("fire history: offline advance with a large damage index" * doctest::test_suite("benchmark")) {
    offline_front::recover(50000);
}
