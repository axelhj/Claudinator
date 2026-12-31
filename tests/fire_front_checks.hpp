#pragma once

#include "fire_front.hpp"
#include "fire_scars.hpp"
#include "gen/forest.hpp"
#include <bit>

namespace fire_front_test {
std::size_t footprint(const fire::Front& front) {
    std::size_t total=0;
    for (const auto& [key,block]:front.blocks()) total+=std::popcount(block.burnt);
    return total;
}

TEST_CASE("fire front: a dry corridor crosses the signed cell seam but stops at a bare patch") {
    fire::Front front(800);
    front.ignite({{-1,0},7},1000);
    REQUIRE(front.spread([](const auto& fresh) {
        for (auto* b:fresh) for (int i=0;i<8;++i)
            if (b->cell.z==0 && b->cell.x*8+i!=2) b->fuel[i]=255;
    }));
    const auto& east=front.blocks().at(grid::key({0,0}));
    CHECK(east.reached[0].at==102);
    CHECK(east.reached[1].at==204);
    CHECK(east.burnt==3u);
    CHECK(footprint(front)==10);
}

TEST_CASE("fire front: a diagonal cannot slip through two disconnected woods") {
    fire::Front front(1200);
    front.ignite({{0,0},0},1800);
    REQUIRE(front.spread([](const auto& fresh) {
        for (auto* b:fresh) if (b->cell==grid::CellCoord{}) b->fuel[0]=b->fuel[9]=255;
    }));
    CHECK(footprint(front)==1);
}

TEST_CASE("fire front: two wave origins merge deterministically without extending deadlines") {
    const auto run=[](bool inverse) {
        fire::Front front(1000);
        const fire::Front::Place left{{0,0},1},right{{0,0},5};
        if (inverse) front.ignite(right,1200);
        front.ignite(left,300);
        if (!inverse) front.ignite(right,1200);
        REQUIRE(front.spread([](const auto& fresh) {
            for (auto* b:fresh) if (b->cell.z==0) for (int i=0;i<8;++i) b->fuel[i]=255;
        }));
        return front;
    };
    const auto a=run(false),b=run(true);
    REQUIRE(footprint(a)==footprint(b));
    for (const auto& [key,bloc]:a.blocks()) {
        const auto& other=b.blocks().at(key);
        CHECK(bloc.burnt==other.burnt);
        for (unsigned i=0;i<64;++i) {
            CHECK(bloc.reached[i].at==other.reached[i].at);
            CHECK(bloc.reached[i].expiry==other.reached[i].expiry);
        }
    }
    const auto& middle=a.blocks().at(grid::key({0,0}));
    CHECK(middle.reached[2].expiry==300);
    CHECK(middle.reached[3].expiry==1200);
    CHECK(middle.reached[3].at==204);
    CHECK(a.blocks().at(grid::key({-1,0})).burnt==128u);
}

TEST_CASE("fire front: a second fire does not reheat the first and blasts remove only their own timer") {
    saves::Cell record,copy;
    auto& d=record.damage;
    d.trees.push_back(tree(1)); // Predates timestamps
    d.charTree(tree(2),78.);
    d.charTree(tree(3),80.);
    d.charTree(tree(4),7000.);
    d.charTree(tree(5),327.);
    d.removeSnag(tree(2).base);
    d.noteBurn(7300.);
    d.burntPatches=std::uint64_t(1)<<7;
    fire::expandScars(d,std::vector<fire::Trunk>{tree(243)});
    auto bytes=saves::encode(record);
    REQUIRE(saves::decode(bytes,copy));
    auto& c=copy.damage;
    REQUIRE(c.trees.size()==5);
    CHECK(c.charTime(0)==-1.);
    CHECK(c.charTime(1)==80.);
    CHECK(c.charTime(2)==7000.);
    CHECK(c.charTime(3)==327.);
    CHECK(c.charTime(4)==7300.);
    bytes.pop_back();
    CHECK_FALSE(saves::decode(bytes,copy));
    d.charTimes.pop_back();
    CHECK_FALSE(saves::decode(saves::encode(record),copy));
}

TEST_CASE("fire front: compact scars expand once against planted roots, preserving gaps and direct damage") {
    saves::Cell record;
    auto& d=record.damage;
    d.coord={-7000,1440};
    d.burntPatches=std::uint64_t(1)|(std::uint64_t(1)<<63);
    d.charTree(tree(17,21),418.);
    d.uprooted.push_back({2,32,8});
    const fire::Trunk shrub{{5,32,6},.55f,0.f,.286f,.9f};
    const std::vector<fire::Trunk> stand{tree(17,21),tree(2,8),tree(4,5),tree(32,5),tree(244,239),shrub};
    saves::Cell copy;
    const auto encoded=saves::encode(record);
    REQUIRE(saves::decode(encoded,copy));
    CHECK(copy.damage.charredAt==418.);
    CHECK(copy.damage.burntPatches==d.burntPatches);
    fire::expandScars(copy.damage,stand);
    fire::expandScars(copy.damage,stand);
    CHECK(copy.damage.burntPatches==0);
    CHECK(copy.damage.trees.size()==3);
    CHECK(copy.damage.uprooted.size()==2);
    CHECK(copy.damage.missing(shrub.base));
    CHECK_FALSE(copy.damage.missing(stand[3].base));
    CHECK(std::none_of(copy.damage.trees.begin(),copy.damage.trees.end(),[&](auto t){return t.base==stand[3].base;}));
    CHECK(saves::encode(copy).size()>encoded.size());
}
}

TEST_CASE("fire front: indexed trees agree with linear searches around duplicate and missing roots") {
    for (int n:{0,3,23,24,500}) {
        fire::Cell cell;
        for (int i=0;i<n;++i) {
            cell.trees.push_back(tree(float(i%100),float(i/100)));
            cell.uprooted.push_back({float(i%100),23.f,float(i/100)});
        }
        if (n) {
            auto duplicate=cell.trees.front();
            duplicate.height+=15.f;
            cell.trees.push_back(duplicate);
        }
        const fire::DamagedRoots roots(cell);
        for (int i=-1;i<=n;++i) {
            const auto v=i>0 ? float(i%100) : -0.f;
            for (float y:{23.f,32.f}) {
                const glm::vec3 p{v,y,float(i/100)};
                const auto t=std::find_if(cell.trees.begin(),cell.trees.end(),[&](auto& trunk){return trunk.base==p;});
                CHECK(roots.missing(p)==cell.missing(p));
                CHECK(roots.burnt(p)==(t!=cell.trees.end()));
                if (t!=cell.trees.end()) CHECK(roots.snag(p)==&*t);
            }
        }
    }
}

TEST_CASE("fire front: a large fire must not turn a distant isolated tree into a second wildfire") {
    const auto frame=town::province::startingArea(town::planet(42)[town::kJungleRegion]);
    const town::Plan plan(frame);
    saves::Region burn;
    burn.summer=true;
    burn.fireTime=1.;
    burn.fireSavedAt=500.;
    const auto origin=plan.startCentre();
    const auto forest=origin+glm::dvec2(12350.,-8260.);
    const auto base=grid::cellAt(forest.x,forest.y);
    // A dense active front with 45 minutes left, plus a saved stand
    // containing a single surviving trunk in a separate area.
    for (int z=0;z<2;++z) for (int x=0;x<2;++x) {
        const grid::CellCoord cell{base.x+x,base.z+z};
        auto roots=gen::fireRoots(gen::plantCell(plan,cell,1));
        int count=0;
        for (const auto& t:roots) if (!t.shrub() && count<80) {
            burn.embers.push_back({{cell,t},1.,0,15300});
            ++count;
        }
    }
    REQUIRE(burn.embers.size()>=256);
    for (double offset:{72000.,-72000.}) for (int i=0;i<60 && burn.stands.empty();++i) {
        const auto p=origin+glm::dvec2(offset,317.*i);
        if (!town::province::covers(frame,p,7000.) || gen::canopyAt(plan,p).density<.9f) continue;
        const auto cell=grid::cellAt(p.x,p.y);
        for (const auto& t:gen::fireRoots(gen::plantCell(plan,cell,1))) {
            if (t.shrub() || glm::length(glm::vec2(t.base.x,t.base.z)-128.f)>48.f) continue;
            burn.embers.push_back({{cell,t},1.,0,15300});
            burn.stands.push_back({cell,{t}});
            break;
        }
    }
    REQUIRE(burn.stands.size()==1);
    const auto remote=burn.stands.front().cell;
    std::vector<saves::Cell> saved;
    REQUIRE(fire::History::recover(frame,frame.id,burn,saved,4100.,&plan));
    CHECK_FALSE(burn.burningNow());
    unsigned patches=0,isolated=0;
    for (const auto& s:saved) {
        const auto& d=s.damage;
        if (d.coord==remote) {
            ++isolated;
            CHECK(d.burntPatches==0);
            CHECK(d.trees.size()==1);
        } else {
            CHECK(glm::distance(grid::cellOrigin(d.coord),forest)<2400.);
            patches+=std::popcount(d.burntPatches);
        }
    }
    CHECK(isolated==1);
    CHECK(patches>=64);
}
