#pragma once

#include "gen/exterior_detail.hpp"
#include "gen/foundation.hpp"
#include "gen/stone_house.hpp"
#include "mesh_checks.hpp"

#include <doctest.h>
#include <array>
#include <set>

TEST_CASE("historic: finishes and rooflines vary without changing window or entrance geometry") {
    using namespace gen;
    std::set<stone::historic::Finish> walls;
    std::set<stone::historic::Balcony> rails;
    unsigned mansards=0,clay=0;
    for (unsigned i=0;i<64;++i) {
        Placement site;
        site.seed=rng::hash(i,9322);
        site.type=BuildingType::Loft;
        site.lot={{-5.8f,-7.f},{5.8f,7.f}};
        site.stone=i%2 ? StoneHouse::Limestone : StoneHouse::Brownstone;
        const auto old=stone::house(site).office;
        REQUIRE(old.historic);
        const auto roof=stone::roof::profile(old);
        walls.insert(stone::historic::finish(old));
        rails.insert(stone::historic::balconyStyle(old));
        mansards+=roof.mansard();
        clay+=roof.tiles.tint.x>1.5f;
        CHECK(roof.shoulderHeight<=roof.rise);
        CHECK(roof.shoulder<=roof.run);
        CHECK(roof.run==doctest::Approx(.5f*old.box.size().y));
        // Reserve the isolation joint on top of the original frontage.
        site.rowFloors=6;
        site.lot.min.x-=.035f;
        site.lot.max.x+=.035f;
        const auto modern=stone::house(site).office;
        CHECK_FALSE(modern.historic);
        CHECK(glm::distance(old.box.size(),modern.box.size())<.0001f);
        const auto& a=old.facade;
        const auto& b=modern.facade;
        CHECK(a.groundHeight==b.groundHeight);
        CHECK(a.floorHeight==b.floorHeight);
        CHECK(a.floors==b.floors);
        CHECK(a.bay==b.bay);
        const auto match=[](const WindowSpec& left,const WindowSpec& right) {
            CHECK(left.width==right.width);
            CHECK(left.height==right.height);
            CHECK(left.sill==right.sill);
            CHECK(left.arch==right.arch);
            CHECK(left.depth==right.depth);
            CHECK(left.glass==right.glass);
        };
        auto ground=b.ground;
        if (old.shops) ground.glass=Glass::Shop;
        match(a.ground,ground);
        match(a.doorSpec,b.doorSpec);
        match(a.a,b.a);
        match(a.top,b.top);
    }
    CHECK(rails.size()==4);
    CHECK(walls.size()==3);
    CHECK(mansards>8);
    CHECK(mansards<50);
    CHECK(clay>5);
}

TEST_CASE("historic: dormers, ironwork and planters clear entrances and scale back at distance") {
    using namespace gen;
    std::vector<Vertex> v;
    MeshBuilder m(v);
    std::array<std::size_t,3> mean{},peak{};
    int planted=0,flowering=0;
    constexpr int samples=72;
    for (int i=0;i<samples;++i) {
        CAPTURE(i);
        Placement site;
        site.seed=rng::hash(i,9322);
        site.type=BuildingType::Loft;
        site.stone=i%2 ? StoneHouse::Limestone : StoneHouse::Brownstone;
        site.partyWalls=i%3==0 ? 10 : i%3==1 ? 2 : 0;
        const float span=.5f*std::array{6.8f,11.6f,16.9f}[(i/3)%3];
        const float depth=.5f*std::array{8.f,14.f,17.f}[(i/4)%3];
        site.lot={{-span,-depth},{span,depth}};
        const auto p=stone::house(site).office;
        const auto wall=footprintWalls(p.box.min,p.box.max,0)[0];
        const float entry=entrance(wall,p.facade).centre().x+p.box.min.x;
        const float top=facadeHeight(p.facade);
        std::size_t last=~std::size_t{};
        float nearPeak=0;
        for (int lod:{0,1,2}) {
            CAPTURE(lod);
            v.clear();
            stone::draw(m,p,lod);
            mesh_checks::checkValid(v);
            REQUIRE(v.size()<last);
            last=v.size();
            CHECK(m.windowId==0);
            if (i%3==0) mean[lod]+=v.size();
            peak[lod]=std::max(peak[lod],v.size());
            float highest=0;
            int blocked=0,doors=0,lights=0,wrongId=0,leaves=0,blooms=0,partyWindow=0,attic=0,stone=0;
            for (const auto& vert:v) {
                const auto q=vert.pos;
                const auto mat=Material(vert.material);
                highest=std::max(highest,q.y);
                const bool porch=std::abs(q.x-entry)<.71f && q.y<2.4f;
                blocked+=porch && q.z>p.box.max.y+.34f;
                doors+=porch && mat==Material::Glass && q.z>p.box.max.y-.32f;
                lights+=mat==Material::Lamp;
                wrongId+=(mat==Material::Lamp)!=(vert.windowId==kEntryLight);
                leaves+=mat==Material::Leaves;
                blooms+=mat==Material::Leaves && (vert.windowId&0xff)==plant::kFlowers;
                attic+=mat==Material::Glass && q.y>top;
                stone+=(vert.windowId>>24)==0x5Au;
                if (mat==Material::Glass && vert.normal.x>.99f && q.x>span-.3f) ++partyWindow;
            }
            if (!lod) {
                nearPeak=highest;
                planted+=leaves>0;
                flowering+=blooms>0;
            }
            CHECK(std::abs(highest-nearPeak)<.54f);
            CHECK(blocked==0);
            if (site.partyWalls) CHECK(partyWindow==0);
            if (lod) CHECK(leaves==0);
            CHECK((attic>0)==(lod<2));
            CHECK((doors>0)==(lod<2));
            CHECK((lights>0)==(lod<2));
            CHECK(wrongId==0);
            CHECK((stone>0)==(lod<2));
        }
    }
    for (auto& n:mean) n/=samples/3;
    MESSAGE("Historic attached houses averaged "<<mean[0]<<" / "<<mean[1]<<" / "<<mean[2]
            <<" vertices, peak for all sites "<<peak[0]<<" / "<<peak[1]<<" / "<<peak[2]);
    CHECK(planted>samples/2);
    CHECK(flowering>samples/3);
    CHECK(mean[0]<15500);
    CHECK(mean[1]<2650);
    CHECK(mean[2]<190);
    CHECK(peak[0]<48000);
    CHECK(peak[1]<7400);
    CHECK(peak[2]<270);
}

TEST_CASE("historic: the footing stays solid and high stoops have clear handrails and cellar grilles") {
    using namespace gen;
    std::vector<Vertex> v;
    MeshBuilder m(v);
    for (unsigned i=0;i<16;++i) {
        Placement site;
        site.seed=rng::hash(i,13826);
        site.type=BuildingType::Loft;
        site.lot={{-6.63f,-7.f},{6.63f,7.f}};
        site.stone=i%2 ? StoneHouse::Limestone : StoneHouse::Brownstone;
        const auto model=stone::house(site);
        const auto& p=model.office;
        const auto front=footprintWalls(p.box.min,p.box.max,0)[0];
        const auto door=entrance(front,p.facade);
        site.footprint=p.box;
        site.base=14.75f;
        site.entry={{p.box.min.x+door.centre().x,-.12f,p.box.max.y},int(i%4+2),.159f};
        for (int lod:{0,1,2}) {
            CAPTURE(i);
            CAPTURE(lod);
            v.clear();
            foundation(m,site,model,lod,lod==2,-1.f);
            mesh_checks::checkValid(v);
            REQUIRE(v.size()>=36);
            CHECK(m.windowId==0);
            int open=0;
            for (std::size_t k=0;k<v.size();++k) {
                const auto q=v[k].pos;
                if (k<36) open+=q.y!=-1.f && q.y!=0.f;
                else open+=q.y>0 || q.z<p.box.max.y || std::abs(q.x-site.entry.start.x)<.94f;
            }
            CHECK(open==0);
            CHECK((v.size()>36)==(lod<2));
            if (lod==2) continue;
            v.clear();
            stone::stoop(m,site,lod);
            mesh_checks::checkValid(v);
            int blocked=0,brass=0;
            for (const auto& vert:v) {
                const auto q=vert.pos;
                const float offset=std::abs(q.x-site.entry.start.x);
                blocked+=offset<.655f || offset>.77f || q.z<site.entry.start.z ||
                         q.z>site.entry.step(site.entry.count-1).max.z ||
                         q.y<site.entry.step(site.entry.count-1).max.y+site.base-.061f;
                brass+=vert.color.r>.73f;
            }
            CHECK(blocked==0);
            CHECK((brass>0)==(!lod));
            CHECK(v.size()<1130);
            v.clear();
            m.windowId=420;
            stone::lantern(m,front,p.facade,lod);
            CHECK(m.windowId==420);
            m.windowId=0;
        }
    }
}
