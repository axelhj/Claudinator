#pragma once

TEST_CASE("F3 keeps a one-second margin and ignores short bounces onto the road") {
    RoadRecovery history;
    const auto sample=[](double t) {
        return RoadRecovery::Pose{{-3800000.+t*40.,62.,3175100.},{1,0,0}};
    };
    for (int i=0;i<=20;++i) history.observe(.1*i,sample(.1*i));
    REQUIRE(history.safe);
    CHECK(history.safe->position==sample(1.).position);
    history.observe(2.1,std::nullopt);
    history.observe(3.,sample(3.));
    history.observe(3.25,std::nullopt);
    CHECK(history.safe->position==sample(1.).position);
    for (int i=0;i<=12;++i) history.observe(4.+.1*i,sample(4.+.1*i));
    CHECK(history.safe->position==sample(4.2).position);
}

TEST_CASE("F3 returns a seated driver to the same road, body and heading") {
    const auto& plan=plan42();
    Play play(plan,nullptr);
    Camera camera;
    REQUIRE_FALSE(play.recoverVehicle());
    const auto& road=plan.roads().roads.front();
    REQUIRE(road.pts.size()>=2);
    const auto at=.5*(road.pts[0]+road.pts[1]);
    const auto d=road.pts[1]-road.pts[0];
    play.spawn(at,float(std::atan2(d.x,-d.y)));
    REQUIRE(settleAfterTravel(play,camera));
    play.seatDriver(true);
    REQUIRE(play.driving());
    const auto car=play.car();
    const auto heading=car->heading();
    for (int i=0;i<120;++i) play.update({},{},1.f/60.f,camera);
    REQUIRE(play.recoverVehicle());
    REQUIRE(settleAfterTravel(play,camera));
    REQUIRE(play.driving());
    CHECK(play.car()==car);
    const auto p=play.travelPosition();
    CHECK(glm::distance(glm::dvec2(p.x,p.z),at)<.75);
    CHECK(std::cos(car->heading()-heading)>.999f);
    CHECK(glm::length(car->velocity())<1.f);
}

TEST_CASE("pressing F2 recalls the last vehicle and immediately seats the player at the current position") {
    const auto& plan=plan42();
    Play play(plan,nullptr);
    Camera camera;
    REQUIRE_FALSE(play.respawnVehicle());
    const auto checkHere=[&] {
        const auto p=play.travelPosition();
        REQUIRE(play.respawnVehicle());
        const auto q=play.travelPosition();
        CHECK(glm::distance(glm::dvec2(p.x,p.z),glm::dvec2(q.x,q.z))<.001);
        CHECK_FALSE(play.boarding());
        CHECK_FALSE(play.onFoot());
    };

    SUBCASE("a driver gets a fresh body without stacking copies or losing paint") {
        float yaw=0.f;
        const auto at=Play::onSidewalk(plan,{0.,0.},yaw);
        play.spawn(at,yaw);
        REQUIRE(settleAfterTravel(play,camera));
        CHECK_FALSE(play.respawnVehicle());
        play.seatDriver(true);
        REQUIRE(play.driving());
        const auto old=play.car()->id();
        const auto heading=play.car()->heading();
        std::vector<VehicleDraw> before,after;
        play.vehicles(before);
        for (int i=0;i<4;++i) checkHere();
        REQUIRE(play.driving());
        CHECK(play.car()->spec().model==gen::Model::Taxi);
        CHECK(play.car()->id()!=old);
        CHECK(std::cos(play.car()->heading()-heading)>.999f);
        CHECK(glm::length(play.car()->velocity())<.01f);
        play.vehicles(after);
        REQUIRE(before.size()==after.size());
        for (std::size_t i=0;i<before.size();++i) CHECK(before[i].paint==after[i].paint);
        REQUIRE(play.toggleCar());
        for (int i=0;i<240 && !play.onFoot();++i) play.update({},{},1.f/60.f,camera);
        REQUIRE(play.onFoot());
        for (int i=0;i<75;++i) play.update({.move={1,0}},{},1.f/60.f,camera);
        checkHere();
        REQUIRE(play.driving());
        CHECK(play.car()->spec().model==gen::Model::Taxi);
        REQUIRE(play.toggleCar());
        for (int i=0;i<240 && !play.onFoot();++i) play.update({},{},1.f/60.f,camera);
        REQUIRE(play.onFoot());
        Play next(plan,nullptr);
        next.inheritInventory(play);
        next.spawn(plan.airfields().back().gate(),0.f);
        REQUIRE(settleAfterTravel(next,camera));
        const auto p=next.travelPosition();
        REQUIRE(next.respawnVehicle());
        REQUIRE(next.driving());
        CHECK(next.car()->spec().model==gen::Model::Taxi);
        CHECK(glm::distance(next.travelPosition(),p)<.25);
    }
    SUBCASE("an airborne helicopter remains airborne") {
        REQUIRE(plan.station());
        play.spawn(plan.station()->pad(),0.f);
        REQUIRE(settleAfterTravel(play,camera));
        REQUIRE(play.toggleCar());
        REQUIRE(play.flying());
        const auto kind=play.plane()->craft();
        checkHere();
        REQUIRE(play.flying());
        play.teleport(plan.airfields().back().gate(),camera);
        REQUIRE(settleAfterTravel(play,camera));
        const auto height=play.plane()->precisePosition().y;
        checkHere();
        REQUIRE(play.flying());
        CHECK(play.plane()->craft()==kind);
        CHECK(std::abs(play.travelPosition().y-height)<.05);
        CHECK(play.plane()->altitude()>30.f);
        REQUIRE(play.toggleCar());
        REQUIRE(play.descent().active());
        REQUIRE(play.toggleCar());
        for (int i=0;i<100;++i) play.update({},{},1.f/60.f,camera);
        CHECK(play.descent().suspended());
    }
    SUBCASE("a motorboat uses its own berth") {
        const auto& ports=plan.harbours();
        const auto berth=std::find_if(ports.begin(),ports.end(),[](const auto& h){return !h.terminal();});
        REQUIRE(berth!=ports.end());
        const auto slip=sea::slip(*berth,gen::BoatKind::Motor);
        play.spawn(slip-berth->along()*2.5,0.f);
        REQUIRE(settleAfterTravel(play,camera));
        for(int i=0;i<180;++i) play.update({},{},1.f/60.f,camera);
        const auto p=play.travelPosition();
        CAPTURE(p.x-slip.x);
        CAPTURE(p.y);
        CAPTURE(p.z-slip.y);
        CAPTURE(play.swimming());
        REQUIRE(play.toggleCar());
        REQUIRE(play.boating());
        const auto kind=play.boat()->kind();
        const auto original=play.boat()->id();
        checkHere();
        checkHere();
        REQUIRE(play.boating());
        CHECK(play.boat()->kind()==kind);
        CHECK(play.boat()->id()!=original);
    }
}

TEST_CASE("F2 respawns a road vehicle on the local slope with fresh tyres and no duplicate") {
    for (auto model:{gen::Model::SuperBike,gen::Model::Sedan}) {
        phys::World world;
        gen::CellColliders floor;
        floor.cell={-14542,9609};
        floor.triangles={{0,0,0},{0,17,100},{100,0,0},{100,0,0},{0,17,100},{100,17,100}};
        world.addStatic(floor);
        const auto origin=grid::cellOrigin(floor.cell);
        const auto at=glm::dvec3(origin.x+50.,8.55,origin.y+50.);
        Cars cars(world);
        cars.respawn({},model,{.2f,.4f,.7f},at,0.f);
        REQUIRE(cars.driving());
        cars.driven()->puncture(0);
        REQUIRE(cars.driven()->flat(0));
        const auto old=cars.driven()->id();
        cars.respawn(old,model,cars.drivenPaint(),at,0.f);
        REQUIRE(cars.driving());
        REQUIRE_FALSE(cars.driven()->flat(0));
        CHECK(cars.driven()->body(1.f)[2].y==doctest::Approx(.1676f).epsilon(.005));
        for (int i=0;i<60;++i) {
            cars.drive({.brake=true},phys::World::kStep);
            world.step();
            cars.afterStep();
        }
        CHECK(cars.driven()->wheelsOnGround()==4);
        CHECK(glm::distance(cars.driven()->precisePosition(),at)<.2);
        CHECK(world.takeCrashes().empty());
        std::vector<phys::Vehicle*> bodies;
        cars.vehicles(bodies);
        CHECK(bodies.size()==1);
    }
}
