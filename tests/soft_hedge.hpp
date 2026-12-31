#pragma once

TEST_CASE("hedges: compression springs back without multiplying forces across joins") {
    phys::HedgeContact contact;
    contact.press({0,0,-1},.3f,{0,0,0});
    const float rebound=contact.acceleration.z;
    CHECK(rebound<-.5f);
    contact.press({0,0,-1},.5f,{0,0,0});
    CHECK(contact.acceleration.z<rebound);
    contact.press({0,0,-1},.4f,{0,0,8});
    const auto force=contact.acceleration;
    CHECK(force.z<3.f*rebound);
    for (int i=0;i<5;++i) contact.press({0,0,-1},.4f,{0,0,8});
    CHECK(contact.acceleration==force);
    CHECK(force.y==0.f);
}

TEST_CASE("hedges: a walk, a run and a car can push through stationary foliage") {
    constexpr auto dt=phys::World::kStep;
    for (int mode:{0,1,2}) {
        const bool driving=mode==2, walk=mode==0;
        const float z=driving ? 17.f : 3.f;
        const auto run=[&](bool hedge) {
            phys::World w;
            floor(w);
            phys::Fences fences(w);
            std::vector<gen::FencePanel> panels;
            for (float x:{-3.f,0.f})
                panels.push_back({.a={x,0,z},.b={x+3,0,z},.height=1.5f,.width=.82f,
                                  .solid=true,.style=gen::FenceStyle::Hedge});
            if (hedge) fences.add({0,0},{},panels);
            float at=0.f;
            if (driving) {
                phys::Vehicle car(w,gen::carSpec(gen::Model::Sedan),{0,.25,0},0.f);
                for (int i=0;i<60;++i) w.step(),car.afterStep();
                for (int i=0;i<270;++i) {
                    car.drive({.throttle=1.f},dt);
                    w.step();
                    car.afterStep();
                    fences.update(car.position());
                }
                CHECK(w.takeCrashes().empty());
                CHECK(car.wheelsOnGround()==4);
                at=car.position().z;
            } else {
                phys::Player player(w,{0,.05,0});
                for (int i=0;i<(walk ? 220 : 90);++i) {
                    player.step({.move={0,1},.walk=walk},dt);
                    w.step();
                }
                at=player.feet().z;
                CHECK(player.onGround());
            }
            JPH::BodyID panel;
            glm::vec3 hit;
            CHECK(w.castRay({0,1,z-1},{0,0,1},2,panel,hit)==hedge);
            CHECK(fences.takeKnocks().empty());
            return at;
        };
        const float free=run(false), through=run(true);
        MESSAGE("Mode ",mode," free ",free," m, hedge ",through," m");
        CHECK(through>z+1.f);
        CHECK(through<free-.025f);
    }
}
