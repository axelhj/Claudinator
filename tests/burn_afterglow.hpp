#pragma once

#include "cars.hpp"
#include "gen/burnt_wood.hpp"
#include "gen/ruins.hpp"
#include "mesh_checks.hpp"
#include "replay_tape.hpp"
#include "vehicle_test.hpp"
#include "vertex_pack.hpp"
#include "vulkan_draw.hpp"

#include <doctest.h>
#include <algorithm>
#include <array>
#include <memory>

namespace burn_afterglow {

TEST_CASE("afterglow: split stems retain their footprint, identity and fire clock at every LOD") {
    using namespace gen::cinders;
    const auto sample=[](const fire::Trunk& trunk,double time) {
        fire::Cell cell;
        cell.charTree(trunk,time);
        gen::Instances trees;
        trees.groups={{gen::Model::PineA,0,2}};
        trees.data={{trunk.base,0,{1,1,1},1},{trunk.base+glm::vec3(3,0,0),0,{1,1,1},1}};
        std::vector<Vertex> mesh;
        gen::burntTrees(mesh,trees,cell,0);
        REQUIRE(trees.data.size()==1);
        CHECK(trees.data.front().pos.x==trunk.base.x+3);
        mesh_checks::checkValid(mesh);
        return mesh;
    };
    for (const auto& t:std::array<fire::Trunk,3>{{
            {{.1f,2,255.7f},.081f,1.63f},{{19,125,43},.28f,4.2f},{{221,2674,198},.52f,10.f}}}) {
        const double stamp=514261.5;
        auto near=sample(t,stamp);
        REQUIRE(near.size()<=220*3);
        REQUIRE(near.size()>=120*3);
        const auto id=near.front().windowId;
        CHECK((id&kMask)==kTag);
        CHECK(((id>>16)&3)==unsigned(Kind::Wood));
        CHECK((id&255u)>60);
        CHECK((id&255u)<=194);
        CHECK(((id>>8)&255u)*gen::cinders::kAshSeconds>=2*dayclock::kCycle);
        CHECK(((id>>8)&255u)*gen::cinders::kAshSeconds<=4*dayclock::kCycle);
        const auto minmax=std::minmax_element(near.begin(),near.end(),[](auto& a,auto& b){return a.pos.y<b.pos.y;});
        CHECK(minmax.first->pos.y<t.base.y);
        CHECK(minmax.second->pos.y>t.base.y+t.height*.9f);
        CHECK(minmax.second->pos.y<t.base.y+t.height*1.25f);
        const auto cold=sample(t,-1.);
        REQUIRE(cold.size()==near.size());
        for (auto i=0u;i<cold.size();++i) {
            REQUIRE(cold[i].pos==near[i].pos);
            REQUIRE(cold[i].uv.x<0.f);
        }
        int cuts=0;
        for (const auto& point:near) {
            if (point.uv.y<0.f) ++cuts;
            const auto packed=pack::unpack(pack::vertex(point));
            REQUIRE(packed.windowId==id);
            REQUIRE(packed.material==unsigned(Material::Rubber));
            REQUIRE(packed.uv.x==stamp);
        }
        CHECK(cuts>0);
        CHECK(cuts<int(near.size()));
        for (int level=1;level<3;++level) {
            fire::Cell cell;
            cell.charTree(t,stamp);
            std::vector<Vertex> mesh;
            gen::Instances trees;
            gen::burntTrees(mesh,trees,cell,level);
            CHECK(mesh.empty());
            REQUIRE(trees.data.size()==1);
            REQUIRE(trees.groups.size()==1);
            const auto& stem=trees.data.front();
            CHECK(stem.pos==t.base);
            CHECK(stem.tint.x==stamp);
            CHECK((kTag|unsigned(stem.tint.y))==id);
            CHECK(stem.scale*kPrototype.height==doctest::Approx(t.height));
            CHECK(stem.scale*stem.tint.z*kPrototype.radius==doctest::Approx(t.radius));
            CHECK(trees.groups.front().model==gen::Model::BurntSnag);
            const auto v=gen::plantMesh(trees.groups.front().model,level-1);
            mesh_checks::checkValid(v);
            CHECK(v.size()<=std::size_t(level==1 ? 200 : 48)*3);
            CHECK(std::all_of(v.begin(),v.end(),[](auto& p){return (p.windowId&0xffff0000u)==kTag;}));
        }
    }
}

TEST_CASE("afterglow: distant burns retain a single compact instance run ahead of projected scorch marks") {
    fire::Cell cell;
    gen::Instances plants;
    constexpr int n=512,blown=19;
    plants.groups={{gen::Model::PineA,0,n}};
    for (int i=0;i<n;++i) {
        const glm::vec3 root{float(4+i%32*8),0,float(5+i/32*13)};
        cell.charTree({root,.25f,4.f},120.);
        if (i<blown) cell.uprooted.push_back(root);
        plants.data.push_back({root,0,{1,1,1},1});
    }
    const glm::vec3 live{65,0,249};
    plants.groups.push_back({gen::Model::Ficus,n,1,live,live,1.f});
    plants.data.push_back({live,0,{1,1,1},1});
    cell.marks.push_back({{12,0,8},{},14,true});
    std::vector<Vertex> mesh;
    auto close=plants;
    gen::burntTrees(mesh,close,cell,0);
    CHECK(mesh.size()<=8*200*3);
    CHECK(close.data.size()==2+n-blown-8);
    mesh.clear();
    gen::burntTrees(mesh,plants,cell,2);
    CHECK(mesh.empty());
    REQUIRE(plants.groups.size()==2);
    CHECK(plants.groups.front().model==gen::Model::Ficus);
    CHECK(plants.groups.front().first==0);
    CHECK(plants.groups.back().model==gen::Model::BurntSnag);
    CHECK(plants.groups.back().first==1);
    CHECK(plants.groups.back().count==n-blown);
    CHECK(plants.scorches==1);
    REQUIRE(plants.data.size()==2+n-blown);
    CHECK(plants.data.front().pos==live);
    CHECK(plants.data[1].pos==cell.trees[blown].base);
    CHECK(plants.data.back().pos==cell.marks.front().centre);
    CHECK(plants.bytes()<=32*(2+n-blown));
}

TEST_CASE("afterglow: fire front overlaps, excavations and uprooting leave only surviving snags") {
    fire::Cell cell;
    const fire::Trunk a{{40,0,20},.28f,4},b{{41,0,50},.31f,5},c{{40,0,80},.23f,4};
    for (const auto& t:{a,b,c,a,b,c}) cell.charTree(t,105.);
    cell.excavations.push_back({.centre=glm::dvec3(b.base)});
    cell.uprooted.push_back(a.base);
    for (int level=0;level<3;++level) {
        gen::Instances trees;
        std::vector<Vertex> mesh;
        gen::burntTrees(mesh,trees,cell,level);
        if (!level) {
            REQUIRE_FALSE(mesh.empty());
            CHECK(mesh.size()<=220*3);
            CHECK(std::all_of(mesh.begin(),mesh.end(),[](auto& v){return v.pos.z>75.f;}));
        } else {
            REQUIRE(trees.data.size()==1);
            CHECK(trees.data.front().pos==c.base);
        }
    }
}

TEST_CASE("afterglow: a later blaze in the same cell leaves older stems cold at every distance") {
    fire::Cell cell;
    constexpr double fresh=5.*dayclock::kCycle;
    cell.charTree({{25,0,50},.25f,3},12.);
    cell.charTree({{51,0,52},.17f,4},fresh);
    for (int level=0;level<3;++level) {
        gen::Instances trees;
        std::vector<Vertex> mesh;
        gen::burntTrees(mesh,trees,cell,level);
        if (!level) {
            REQUIRE_FALSE(mesh.empty());
            CHECK(std::all_of(mesh.begin(),mesh.end(),[](auto& v){
                return v.uv.x==(v.pos.x<35.f ? 12. : fresh);
            }));
        } else {
            REQUIRE(trees.data.size()==2);
            CHECK(trees.data.front().tint.x==12.f);
            CHECK(trees.data.back().tint.x==fresh);
        }
    }
}

TEST_CASE("afterglow: a wreck retains its silhouette with dark glazing and longer lived tyres") {
    using namespace gen::cinders;
    CHECK(vk::DrawUniforms{}.uBurnAge<0.f);
    CHECK(offsetof(vk::DrawUniforms,uFireTime)+4==offsetof(vk::DrawUniforms,uHeadlightPosition));
    CHECK(offsetof(vk::DrawUniforms,uBurnAge)+4==offsetof(vk::DrawUniforms,uTreeViewer));
    const auto model=gen::Model::Sedan;
    auto body=gen::carParts(model,false).body;
    const auto wheels=gen::carWheel(model);
    body.insert(body.end(),wheels.begin(),wheels.end());
    const auto original=body;
    wreck(body);
    REQUIRE(body.size()==original.size());
    int panels=0;
    std::array<unsigned,4> pulses{};
    std::array<int,4> surfaces{};
    for (std::size_t i=0;i<body.size();++i) {
        const auto& v=body[i];
        REQUIRE(v.pos==original[i].pos);
        REQUIRE(v.normal==original[i].normal);
        if (original[i].material==unsigned(Material::CarPaint)) {
            ++panels;
            REQUIRE(v.material==original[i].material);
            REQUIRE(v.color==original[i].color);
        } else REQUIRE(v.material==unsigned(Material::Rubber));
        const auto id=pack::unpack(pack::vertex(v)).windowId;
        REQUIRE((id&kMask)==kTag);
        const auto part=(id>>16)&3;
        ++surfaces[part];
        pulses[part]=id&255u;
        REQUIRE(((id>>8)&255u)*gen::cinders::kAshSeconds>=2*dayclock::kCycle);
        REQUIRE(((id>>8)&255u)*gen::cinders::kAshSeconds<=4*dayclock::kCycle);
    }
    CHECK(panels>0);
    CHECK(surfaces[unsigned(Kind::Wood)]==0);
    CHECK(surfaces[unsigned(Kind::Glass)]>0);
    CHECK(pulses[unsigned(Kind::Glass)]==0);
    CHECK(pulses[unsigned(Kind::Steel)]>60);
    CHECK(pulses[unsigned(Kind::Tyre)]>pulses[unsigned(Kind::Steel)]);
}

TEST_CASE("afterglow: cooling smoke ends before the body paint turns to carbon") {
    using namespace gen::cinders;
    const glm::vec3 blue(.09f,.24f,.68f);
    CHECK(paint(blue,0)==blue);
    CHECK(gen::cinders::smoke(0)==.7f);
    CHECK(gen::cinders::smoke(25)==.7f);
    CHECK(gen::cinders::smoke(75)>0.f);
    CHECK(gen::cinders::smoke(75)<.7f);
    CHECK(gen::cinders::smoke(float(kTyreSeconds))==0.f);
    const auto cold=paint(blue,4.f*float(dayclock::kCycle));
    CHECK(cold.b<.05f);
    auto previous=blue;
    for (int i=1;i<=420;++i) {
        const auto shade=paint(blue,float(i));
        REQUIRE(shade.b<previous.b);
        REQUIRE(shade.b>cold.b+.08f);
        previous=shade;
    }
    CHECK(paint(blue,480.f)==cold);
    CHECK(paint(blue,-1.f)==cold);
}

TEST_CASE("afterglow: a disabled patrol car keeps cooling after its patrol slot is freed") {
    phys::World world;
    vehicle_test::floor(world);
    Cars cars(world);
    constexpr glm::vec3 white(.9f,.89f,.88f);
    constexpr auto model=gen::Model::Van;
    auto van=std::make_unique<phys::Vehicle>(world,gen::carSpec(model),glm::dvec3(3,0,3),0.f);
    const auto id=van->id();
    cars.adoptWreck(std::move(van),white,48.f);
    CHECK_FALSE(cars.driving());
    CHECK_FALSE(cars.enter({3,0,3}));
    CHECK(world.bodies().IsAdded(id));
    CHECK(cars.target(id)==nullptr);
    std::vector<fx::Source> fires;
    cars.fires(fires);
    REQUIRE(fires.size()==1);
    CHECK(fires.front().smoke==gen::cinders::smoke(48.f));
    cars.hurt({},372.f);
    std::vector<VehicleDraw> draws;
    cars.draws(1.f,draws);
    REQUIRE(draws.size()==1);
    CHECK(draws.front().burnt);
    CHECK(draws.front().patrol);
    CHECK(draws.front().burnAge==420.f);
    CHECK(draws.front().model==model);
    CHECK(draws.front().paint==white);
    CHECK(cars.takeBlasts().empty());
    cars.update({410.f,0,0});
    draws.clear();
    cars.draws(1.f,draws);
    CHECK(draws.empty());
}

TEST_CASE("afterglow: a burning car crosses the explosion once and cools on its own replay clock") {
    phys::World world;
    vehicle_test::floor(world);
    Cars cars(world);
    constexpr auto model=gen::Model::Sedan;
    cars.adopt(std::make_unique<phys::Vehicle>(world,gen::carSpec(model),glm::dvec3(3,0,3),0.f),model,glm::vec3(1));
    const auto snapshot=[&](double t) {
        replay::Frame out;
        out.time=t;
        out.smokeTime=t+145.;
        cars.draws(1.f,out.cars);
        REQUIRE(out.cars.size()==1);
        return out;
    };
    cars.hurt({{cars.driven()->id(),JPH::BodyID(),{1,0,0},35.f}},Cars::kFireAfter+Cars::kBurnTime-.5f);
    const auto flame=snapshot(0.);
    CHECK_FALSE(flame.cars.front().burnt);
    CHECK(flame.cars.front().burnAge<0.);
    cars.hurt({},.5f);
    const auto shell=snapshot(.5);
    REQUIRE(shell.cars.front().burnt);
    CHECK(shell.cars.front().burnAge==0.f);
    CHECK(cars.takeBlasts().size()==1);
    cars.hurt({},.5f);
    const auto hot=snapshot(1.);
    CHECK(hot.cars.front().burnAge==.5f);
    replay::Frame out;
    replay::Sample{flame,shell,.5,.25}.interpolate(out);
    CHECK_FALSE(out.cars.front().burnt);
    CHECK(out.cars.front().burnAge<0.);
    replay::Sample{shell,hot,.5,.75}.interpolate(out);
    CHECK(out.cars.front().burnAge==.25f);
    CHECK(out.smokeTime==145.75);
    std::vector<fx::Source> sources;
    cars.fires(sources);
    REQUIRE(sources.size()==1);
    CHECK(sources.front().smoke==.7f);
    cars.hurt({},419.5f);
    const auto warm=snapshot(420.5);
    CHECK(warm.cars.front().burnAge==420.f);
    replay::Sample{hot,warm,.5,210.75}.interpolate(out);
    CHECK(out.cars.front().burnAge==210.25f);
    CHECK(out.cars.front().paint==hot.cars.front().paint);
    CHECK(out.smokeTime==355.75);
    cars.hurt({},4.f*float(dayclock::kCycle)-420.f);
    const auto old=snapshot(1.+dayclock::kCycle*4);
    sources.clear();
    cars.fires(sources);
    CHECK(sources.empty());
    CHECK(old.cars.front().burnAge>=4.*dayclock::kCycle);
    CHECK(cars.takeBlasts().empty());
}

}
