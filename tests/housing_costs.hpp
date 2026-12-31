#pragma once

#include "residents.hpp"
#include "vertex_pack.hpp"

#include <doctest.h>
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <string>

namespace housing_test {

inline void measure(const People& models) {
    using namespace gen;
    using Clock=std::chrono::steady_clock;
    const auto* count=std::getenv("TOWN_HOUSING_PERF");
    const int n=count ? std::clamp(std::atoi(count),20,500) : 32;
    phys::World world;
    Residents residents(world,&models);
    for (int type=0;type<5;++type) {
        struct Cost {
            std::vector<double> samples;
            void add(Clock::time_point start,int runs=1) {
                samples.push_back(std::chrono::duration<double,std::micro>(Clock::now()-start).count()/runs);
            }
            double percentile(double p) {
                std::sort(samples.begin(),samples.end());
                return samples[std::size_t(p*(samples.size()-1))];
            }
        };
        Cost layout,mesh,packing,physics,scene,preview,spawn,animation;
        std::vector<int> variants;
        std::vector<glm::dvec3> feet;
        std::vector<glm::mat4> joints;
        std::size_t vertices=0,packed=0,boxes=0,people=0,parts=0;
        for (int i=0;i<n;++i) {
            Placement p;
            p.seed=301+17*i;
            p.type=type==0 ? BuildingType::RowHouse : type==1 ? BuildingType::Loft :
                   type==3 ? BuildingType::HighRise : BuildingType::Office;
            glm::vec2 half(12+4*(i%4),12+3*(i%5));
            if (type==0) {
                p.rowHouse=RowHouse::Owned;
                p.row={1,3,7};
                half={3.62f,5.74f};
            }
            if (type==1) {
                p.apartments=7;
                half={8.43f+1.314f*(i%6),8.56f+.85f*(i%5)};
            }
            if (type==4) {
                p.facility=Facility::Headquarters;
                half={16,14};
            }
            p.footprint=p.lot={-half,half};
            const auto plan=interiorPlan(p,{0,0});
            REQUIRE(plan);
            const int floor=i%std::min(3,int(plan->floors.size()));
            auto t=Clock::now();
            parts+=interiorLayout(*plan,floor).parts.size();
            layout.add(t);
            t=Clock::now();
            const auto shell=interiorShell(*plan,floor);
            mesh.add(t);
            vertices+=shell.mesh.size();
            boxes+=shell.collision.boxes.size();
            t=Clock::now();
            const auto render=pack::indexedCell(shell.mesh);
            packing.add(t);
            packed+=render.vertices.size();
            t=Clock::now();
            const auto bodyPlan=interiorCollision(*plan,floor);
            physics.add(t);
            t=Clock::now();
            auto bodies=world.addStatic(bodyPlan);
            scene.add(t);
            t=Clock::now();
            residents.show(*plan,floor,false);
            preview.add(t);
            people+=residents.count();
            t=Clock::now();
            residents.show(*plan,floor,true);
            spawn.add(t);
            world.step();
            t=Clock::now();
            for (int j=0;j<12;++j) {
                residents.update(1.f/60.f,{});
                variants.clear();
                feet.clear();
                joints.clear();
                residents.draws(variants,feet,joints);
            }
            animation.add(t,12);
            CHECK(int(variants.size())==residents.count());
            residents.clear();
            world.remove(bodies);
        }
        constexpr const char* names[]={"row","flats","office","tower","police"};
        MESSAGE(std::string(names[type])<<" floor average "<<vertices/n<<"/"<<packed/n<<" vertices "<<parts/n<<" parts "<<boxes/n<<" boxes "<<double(people)/n
                <<" people, CPU median/P95 us layout "<<layout.percentile(.5)<<"/"<<layout.percentile(.95)
                <<" mesh "<<mesh.percentile(.5)<<"/"<<mesh.percentile(.95)
                <<" pack "<<packing.percentile(.5)<<"/"<<packing.percentile(.95)
                <<" collision "<<physics.percentile(.5)<<"/"<<physics.percentile(.95)
                <<" Jolt "<<scene.percentile(.5)<<"/"<<scene.percentile(.95)
                <<" preview "<<preview.percentile(.5)<<"/"<<preview.percentile(.95)
                <<" spawn "<<spawn.percentile(.5)<<"/"<<spawn.percentile(.95)
                <<" animation "<<animation.percentile(.5)<<"/"<<animation.percentile(.95));
    }
}
}
