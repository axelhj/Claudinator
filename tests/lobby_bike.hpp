#pragma once

TEST_CASE("a bike left inside an office lobby can be mounted and dismounted with F") {
    const auto& plan=plan42();
    const auto& shop=plan.showrooms().front();
    const glm::vec2 f(shop.front);
    Play play(plan,nullptr);
    Camera camera;
    visit(play,camera,shop);
    walk(play,camera,-f,7.7f);
    walk(play,camera,{-f.y,f.x},1.15f);
    REQUIRE(play.toggleCar());
    REQUIRE(play.boarding());
    for (int i=0;i<480 && play.boarding();++i) play.update({},{},dt,camera);
    REQUIRE(play.driving());
    REQUIRE(gen::isBike(play.car()->spec().model));
    const auto bike=play.car()->id();
    std::optional<gen::InteriorPlan> office;
    for (int x : {-1,0}) for (int z : {-1,0}) {
        for (const auto& b:gen::planCell(plan,{x,z})) {
            if (b.type!=gen::BuildingType::Office) continue;
            auto p=gen::interiorPlan(b,grid::cellOrigin({x,z}));
            if (p && (!office || glm::length(p->origin)<glm::length(office->origin))) office=std::move(p);
        }
    }
    REQUIRE(office);
    auto point=[&](float x,float z) { return office->world(office->door+glm::vec3(x,.13f,z)); };
    const auto gate=point(0,4);
    play.teleport({gate.x,gate.z},camera);
    for (int i=0;i<6000 && !play.settled();++i) {
        play.update({}, {},dt,camera);
        std::this_thread::sleep_for(std::chrono::milliseconds(3));
    }
    REQUIRE(play.driving());
    const auto yaw=std::atan2(office->front.x,office->front.y);
    SUBCASE("ride in through an intact street entrance without pressing F") {
        const auto forward=-office->front;
        const auto facing=std::atan2(forward.x,forward.y);
        const auto here=[&] { return office->local(play.car()->precisePosition())-office->door; };
        CAPTURE(office->seed);
        CAPTURE(office->aperture.x);
        play.world().relocate(bike,point(0,4.f),facing,glm::vec3(forward.x,0.f,forward.y)*3.f);
        play.setDrive({.throttle=.24f});
        for (int i=0;i<320 && play.driving();++i) {
            play.update({},{},dt,camera);
            if (i>=2 && play.driving() && here().z< -2.f) break;
        }
        REQUIRE(play.driving());
        const auto reached=here();
        CAPTURE(reached.x);
        CAPTURE(reached.y);
        CAPTURE(reached.z);
        CHECK(play.car()->id()==bike);
        CHECK(reached.z< -1.95f);
        REQUIRE(play.interior());
        CHECK(play.interior()->seed==office->seed);
        CHECK(play.insideBuilding());
    }
    SUBCASE("mount and dismount a parked bike in the lobby") {
        play.world().relocate(bike,point(-1.1f,1.3f),yaw,{});
        for (int i=0;i<4;++i) play.update({},{},dt,camera);
        REQUIRE(play.toggleCar());
        CHECK(play.outfit()==People::kJacket);
        REQUIRE(play.toggleInterior());
        REQUIRE(play.interior());
        play.world().relocate(bike,point(-1.1f,-2.5f),yaw,{});
        walk(play,camera,-office->front,3.8f);
        REQUIRE(play.insideBuilding());
        for (int i=0;i<3;++i) {
            REQUIRE_FALSE(play.toggleInterior());
            REQUIRE(play.toggleCar());
            for (int step=0;step<480 && play.boarding();++step) play.update({},{},dt,camera);
            CHECK(play.driving()==(i!=1));
            if (play.driving()) CHECK(play.car()->id()==bike);
        }
    }
}
