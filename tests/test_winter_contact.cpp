#include "black_ice.hpp"
#include "seat_frame.hpp"
#include "vehicle_test.hpp"
#include "weather.hpp"

#include <doctest.h>
#include <cmath>

TEST_CASE("weather presets clear the last shower and animate gaps in both sky and cloud shadow") {
    using M=weather::Mode;
    CHECK(weather::nextMode(M::Clear)==M::Rain);
    weather::Current weatherNow;
    auto frame=[&](M mode) {
        auto light=dayclock::at(375.);
        weatherNow.update(light,weather::forecast(gen::TreeSeason::Winter,mode,12,100.),.1f,0.f,false,false,mode);
        CHECK(light.uniforms()[11]==light.cloudBreaks);
        return light;
    };
    CHECK(frame(M::Rain).weather.y==1.f);
    auto transition=frame(M::Scattered);
    CHECK(transition.cloudBreaks>0.f);
    CHECK(transition.cloudBreaks<1.f);
    for (auto mode:{M::Scattered,M::Overcast,M::Sunshine}) {
        for (int i=0;i<60;++i) frame(mode);
        const auto dry=frame(mode);
        CHECK(dry.cloudBreaks==(mode==M::Scattered ? 1.f : 0.f));
        CHECK(dry.weather.x==1.f);
        CHECK(dry.weather.y==0.f);
        CHECK(dry.weather.w==0.f);
        CHECK(dry.sunshine==(mode==M::Sunshine ? 1.f : 0.f));
    }
}

TEST_CASE("winter ice: invisible patches stay fixed in both directions and only winter enables them") {
    using M=weather::Mode;
    using S=gen::TreeSeason;
    CHECK(weather::icyRoads(S::Summer,M::Snow));
    CHECK(weather::icyRoads(S::Winter,M::Auto));
    for (auto mode:{M::Clear,M::Sunshine,M::Rain,M::Scattered,M::Overcast}) {
        CHECK_FALSE(weather::icyRoads(S::Winter,mode));
        CHECK_FALSE(weather::icyRoads(S::Summer,mode));
    }
    CHECK_FALSE(weather::icyRoads(S::Summer,M::Auto));
    const phys::BlackIce frozen{42,true},dry{42,false},again{42,true},other{18,true};
    int different=0;
    for (int i=-100;i<=100;++i) {
        const auto patch=frozen.patch(i-20000,21000+i);
        const auto grip=frozen.grip(patch.centre);
        CHECK(grip<=.36f);
        CHECK(grip>=.18f);
        CHECK(dry.grip(patch.centre)==1.f);
        CHECK(again.grip(patch.centre)==grip);
        if (other.grip(patch.centre)!=grip) ++different;
    }
    CHECK(different>=190);
    // Find a patch crossing a sample square boundary. There must not be a
    // step back to full friction at a grid line or at a negative coordinate.
    for (int j=-1000;j<1000;++j) {
        const auto p=frozen.patch(-2,j);
        const double edge=-phys::BlackIce::spacing;
        if (std::abs(p.centre.x-edge)>p.radius-1.1) continue;
        CHECK(frozen.grip({edge-.01,p.centre.y})<.37f);
        CHECK(frozen.grip({edge+.01,p.centre.y})<.37f);
        return;
    }
    FAIL("No patch at a square boundary");
}

TEST_CASE("winter ice: irregular few-metre to tens-of-metres crossings about every two kilometres") {
    int spots=0,shortOnes=0,longOnes=0,distance=0;
    for (int n=0;n<40;++n) {
        const phys::BlackIce ice{std::uint64_t(n),true};
        const double angle=n*1.2958;
        const glm::dvec2 forward(std::cos(angle),std::sin(angle));
        const glm::dvec2 start{4.e6+n*200.125,-3.9e6+.375*n};
        int run=0;
        for (int m=0;m<50000;++m) {
            const auto p=start+forward*double(m);
            if (ice.grip(p)<.9999f) {
                if (!run++) ++spots;
            } else if (run) {
                if (run>=3 && run<=9) ++shortOnes;
                if (run>=20 && run<=36) ++longOnes;
                run=0;
            }
            ++distance;
        }
    }
    REQUIRE(spots>0);
    const auto interval=double(distance)/spots;
    MESSAGE("Across " << distance/1000 << " km, " << spots << " ice patches, mean interval " << interval << " m");
    CHECK(interval>1750.);
    CHECK(interval<2250.);
    CHECK(shortOnes>90);
    CHECK(longOnes>160);
}

TEST_CASE("winter ice: Jolt tyre contact reduces braking on the patch and preserves dry roads") {
    for (auto model:{gen::Model::Sedan,gen::Model::SuperBike}) {
        auto after=[&](bool winter,bool paved) {
            phys::World w;
            vehicle_test::floor(w);
            w.ice={3,winter};
            // Select a broad patch so both axles stay on it during the stop.
            for (;w.ice.patch(0,0).radius<12.;++w.ice.seed) {}
            const auto p=w.ice.patch(0,0).centre;
            phys::Vehicle car(w,gen::carSpec(model),{p.x,.28,p.y-4.},0.f);
            vehicle_test::run(w,car,{.asphalt=paved},1.f);
            w.bodies().SetLinearVelocity(car.id(),JPH::Vec3(0,0,14));
            vehicle_test::run(w,car,{.brake=true,.asphalt=paved},.5f);
            return car.forwardSpeed();
        };
        const auto dry=after(false,true),icy=after(true,true);
        MESSAGE("Brake from 14 m/s, after half a second on dry " << dry << " m/s, ice " << icy << " m/s");
        CHECK(icy>dry+1.f);
        CHECK(after(false,false)==doctest::Approx(after(true,false)));
    }
}

TEST_CASE("vehicle occupants: driver seat and riding pose follow chassis at four million metres") {
    phys::World w;
    double worst=0.,quantized=0.;
    for (const auto model:{gen::Model::Sedan,gen::Model::SuperBike}) {
        const auto start=glm::dvec3(4'000'000.102,31.,-4'000'000.113);
        phys::Vehicle car(w,gen::carSpec(model),start,.72f);
        const auto at=gen::isBike(model) ? glm::vec3(0) : gen::carCabin(model).seat;
        w.bodies().SetLinearVelocity(car.id(),JPH::Vec3(7,0,9));
        for (int frame=0;frame<24;++frame) {
            car.drive({},phys::World::kStep);
            w.step();
            car.afterStep();
            for (float alpha:{0.f,.1f,.45f,.72f,1.f}) {
                const auto centre=car.precisePosition(alpha);
                const auto local=car.visualBody(alpha,centre);
                const auto expected=centre+glm::dvec3(glm::mat3(local)*at);
                const auto old=glm::dvec3(car.visualBody(alpha)*glm::vec4(at,1.f));
                const SeatFrame pose(car,alpha);
                CHECK(pose.origin==centre);
                worst=std::max(worst,glm::distance(pose.at(at),expected));
                quantized=std::max(quantized,glm::distance(old,expected));
            }
        }
    }
    MESSAGE("Maximum seat position error at four million metres, before " << quantized << " m, after " << worst << " m");
    CHECK(quantized>.08);
    CHECK(worst<.00001);
}
