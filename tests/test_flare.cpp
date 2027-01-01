#include "gen/weapon.hpp"
#include "mesh_checks.hpp"
#include "play.hpp"
#include "street_lights.hpp"
#include "stream_fixture.hpp"
#include "weather.hpp"

#include <doctest.h>
#include <algorithm>

TEST_CASE("flare: slot one leads with a refillable ranged signal pistol") {
    using namespace weapons;
    Inventory pack;
    REQUIRE(pack.select(1));
    REQUIRE(pack.selected()==Id::Flare);
    CHECK_FALSE(spec(pack.selected()).melee());
    CHECK(pack.ammo(Id::Flare)==kFlares);
    REQUIRE(pack.fire(false));
    CHECK(pack.ammo(Id::Flare)==kFlares-1);
    CHECK_FALSE(pack.fire(false));
    pack.update(2.f,true);
    CHECK_FALSE(pack.fire(true));
    REQUIRE(pack.select(1));
    CHECK(pack.selected()==Id::Knife);
    REQUIRE(pack.select(1));
    CHECK(pack.selected()==Id::Hands);
    REQUIRE(pack.purchase(Id::Flare));
    CHECK(pack.ammo(Id::Flare)==kFlares);
    CHECK_FALSE(pack.carriesBag());
    const auto model=gen::weaponParts(Id::Flare);
    mesh_checks::checkValid(model.body,.35f);
    CHECK(std::any_of(model.body.begin(),model.body.end(),[](auto& v) {
        return v.material==unsigned(Material::TrimPaint) && v.color.x>.9f;
    }));
}

TEST_CASE("flare: ballistic climb, drift under the drogue and a short afterglow") {
    const glm::dvec3 from(4096000.,3.,1000000.);
    const glm::dvec2 wind(2.,-1.);
    weapons::Flare a{from,{0,weapons::Flare::kLaunch,0}};
    auto b=a;
    a.advance(4.5,wind);
    CHECK(a.position.y>115.);
    CHECK(std::abs(a.velocity.y)<5.);
    a.advance(4.,wind);
    for (int i=0;i<510;++i) b.advance(1./60.,wind);
    CHECK(glm::distance(a.position,b.position)<1.e-5);
    CHECK(glm::distance(a.velocity,b.velocity)<1.e-5);
    CHECK(a.velocity.y< -5.);
    CHECK(a.velocity.y> -6.);
    CHECK(a.position.y>80.);
    CHECK(a.position.x>from.x+8.);
    CHECK(a.position.z<from.z-4.);
    a.land(from);
    a.advance(2.9,wind);
    CHECK(a.alive());
    CHECK(a.position==from);
    a.advance(.2,wind);
    CHECK_FALSE(a.alive());
    weapons::Flare low{from,{64.,0.,0.}};
    low.advance(.5,wind);
    CHECK(low.position.x>from.x+30.);
    CHECK(low.position.y>1.5);
    CHECK(low.position.y<2.);
}

TEST_CASE("flare: winter, selected snow and a receding snowfall all prevent ignition") {
    using namespace weather;
    using S=gen::TreeSeason;
    for (auto s:{S::Spring,S::Autumn,S::Summer,S::Winter}) {
        CHECK(flareIgnition(s,Mode::Rain,0.f)==(s!=S::Winter));
        CHECK(flareIgnition(s,Mode::Clear,0.f)==(s!=S::Winter));
        CHECK_FALSE(flareIgnition(s,Mode::Snow,0.f));
        CHECK_FALSE(flareIgnition(s,Mode::Auto,.01f));
    }
}

TEST_CASE("flare: an entire snow front and the last melting flakes block fire under shelter too") {
    using namespace weather;
    using S=gen::TreeSeason;
    Current sky;
    dayclock::Light light{};
    auto tick=[&](S season,Mode mode,double seconds) {
        const auto target=forecast(season,mode,42,seconds);
        sky.update(light,target,.1f,4.f,true,false,mode);
        CHECK(light.precipitationDensity==0.f);
        return flareIgnition(season,mode,sky.sky.w);
    };
    float peak=0.f;
    for (int i=0;i<1200;++i) {
        REQUIRE_FALSE(tick(S::Winter,Mode::Auto,i*.1));
        peak=std::max(peak,sky.sky.w);
    }
    CHECK(peak>.5f);
    CHECK_FALSE(tick(S::Summer,Mode::Snow,0.));
    CHECK_FALSE(tick(S::Summer,Mode::Rain,.1));
    CHECK(sky.sky.w>0.f);
    for (int i=0;i<80;++i) tick(S::Summer,Mode::Rain,i*.1);
    CHECK(tick(S::Summer,Mode::Rain,9.));
    CHECK(sky.sky.y>.99f);
    CHECK_FALSE(tick(S::Winter,Mode::Sunshine,10.));
}

TEST_CASE("flare: signal lights respect facade and street light budgets after a camera rebase") {
    fire::FacadeBlock block;
    fx::Particles fx;
    const glm::dvec3 origin(4321000.,0.,-610000.);
    const glm::dvec3 delta(.123,18.,2.34);
    fx.signal(origin+delta,1.f,.88f);
    fx.trail(origin,{},.06f);
    lighting::signals(block,fx.all(),origin,{});
    REQUIRE(block.header.w==1.f);
    CHECK(glm::distance(glm::vec3(block.patches[0].centre),glm::vec3(delta))<1.e-4f);
    const std::array<glm::dvec4,2> bars{{{origin+delta,-1.},{origin-delta,-2.}}};
    block.header={};
    lighting::signals(block,fx.all(),origin,{},bars);
    CHECK(block.header.w==3.f);
    CHECK(block.patches[0].centre.w>0.f);
    CHECK(block.patches[0].bounds.w==-1.f);
    CHECK(block.patches[0].frame.w==-2.f);
    CHECK(glm::distance(glm::vec3(block.patches[0].frame),-glm::vec3(delta))<1.e-4f);
    block.header={46.f,5.f,90.f,0.f};
    lighting::signals(block,fx.all(),origin,{},bars);
    CHECK(block.header.w==0.f);
    block.header={};
    for (int i=0;i<7;++i) fx.signal(origin+delta,2.f,.93f);
    lighting::signals(block,fx.all(),origin,{},bars);
    CHECK(block.header.w==4.f);
    CHECK(block.patches[0].span.w>0.f);
    fx.update({},Play::kWind,.02f);
    REQUIRE(fx.all().size()==1);
    CHECK(fx.all().front().kind==fx::Kind::Trail);
}

TEST_CASE("flare: tree and house contact is seasonal without an explosion" * doctest::test_suite("full")) {
    const auto& plan=plan42();
    for (const auto& plot:plan.plots()) {
        if (plot.zone!=grid::Zone::Residential) continue;
        const auto cell=grid::cellAt(plot.centre.x,plot.centre.y);
        const auto origin=grid::cellOrigin(cell);
        for (const auto& b:gen::planCell(plan,cell)) {
            if (b.type!=gen::BuildingType::Victorian) continue;
            const auto context=gen::interiorPlan(b,origin);
            if (!context) continue;
            const auto front=context->world(context->door+glm::vec3(0,0,2.4f));
            Play play(plan,nullptr);
            Camera camera;
            play.spawn({front.x,front.z},0.f);
            auto advance=[&](){ play.update({},{},1.f/60.f,camera); };
            stream_test::until([&] { advance(); return play.settled(); });
            play.selectWeapon(1);
            REQUIRE(play.inventory().selected()==weapons::Id::Flare);
            play.setAiming(true);
            play.update({},{0,-900},1.f/60.f,camera);
            CHECK(camera.pitch>1.39f);
            const auto target=context->world(context->door+glm::vec3(0,1.5f,-1.f));
            const auto start=play.travelPosition()+glm::dvec3(0,1.4,0);
            const auto root=start+.62*glm::normalize(target-start)-glm::dvec3(origin.x,1.4,origin.y);
            play.fires().load(cell,{{glm::vec3(root),.14f,3.8f}});
            using S=gen::TreeSeason;
            using M=weather::Mode;
            for (const auto& [season,mode]:{std::pair{S::Summer,M::Snow},std::pair{S::Winter,M::Rain},
                                           std::pair{S::Summer,M::Rain}}) {
                const auto sky=weather::forecast(season,mode,42,dayclock::kMidnight);
                const bool dry=weather::flareIgnition(season,mode,sky.w);
                CHECK(dry==(mode==M::Rain && season!=S::Winter));
                play.allowFlareIgnition(dry);
                camera.place(start);
                camera.lookAt(target);
                REQUIRE(play.shoot(camera));
                CHECK_FALSE(play.policeRecord().history().pending.empty());
                CHECK(play.policeRecord().wanted().level==0);
                CHECK(play.lastWeapon()==weapons::Id::Flare);
                for (int i=0;i<8;++i) advance();
                CHECK(std::any_of(play.particles().begin(),play.particles().end(),[](auto& p) {
                    return p.kind==fx::Kind::Signal;
                }));
                CHECK(play.detonations().empty());
                CHECK(bool(play.fires().state(cell,b.seed))==dry);
                CHECK(play.fires().embers().empty()!=dry);
                CHECK((play.policeRecord().history().spawn>0)==dry);
                for (int i=0;i<70;++i) advance();
            }
            const auto total=play.policeRecord().history().total;
            REQUIRE(total>0);
            CHECK(total==play.policeRecord().history().spawn);
            play.hurtPlayer(1.f);
            CHECK(play.policeRecord().history().pending.empty());
            CHECK(play.policeRecord().history().spawn==0);
            CHECK(play.policeRecord().history().total==total);
            return;
        }
    }
    FAIL("No house for the flare contact test");
}
