#include "armoury_raster.hpp"
#include "map_fuel.hpp"
#include "armoury_stock.hpp"
#include "armoury_visit.hpp"
#include "gen/armoury.hpp"
#include "play.hpp"
#include "shared_plan.hpp"
#include <chrono>
#include <thread>
#include "gen/colliders.hpp"
#include "gen/parcel_ground.hpp"
#include "gen/vegetation.hpp"
#include "physics.hpp"
#include "player.hpp"
#include "weapons.hpp"
#include "world.hpp"

#include <doctest.h>
#include <cmath>

namespace {
namespace store=gen::armoury;

gen::Placement sampleShop() {
    gen::Placement p;
    p.type=gen::BuildingType::Loft;
    p.outline={town::Profile::StreetWing,22};
    p.centre={120,177};
    p.footprint={{-7,-3.5f},{7,3.5f}};
    p.forward={.6f,.8f};
    p.footing=40.f;
    p.base=41.f;
    return p;
}

TEST_CASE("armoury: both maps mark the outside step of a rotated court at distant coordinates") {
    const grid::CellCoord cell{-18620,23144};
    const auto p=sampleShop();
    const auto site=store::locate(p);
    const auto marker=town::gunshopMarker(p,cell);
    const auto curb=site.local({marker.x,site.floor+site.lip,marker.y},grid::cellOrigin(cell));
    CHECK(std::abs(curb.x-store::start)<.001f);
    CHECK(std::abs(curb.z+.5f*store::width)<.001f);
}

TEST_CASE("armoury: the entrance stays behind the house and below the iron railing") {
    auto site=store::locate(sampleShop());
    site.steps=18;
    for (int lod:{0,1}) {
        CAPTURE(lod);
        std::vector<Vertex> mesh;
        store::draw(mesh,site,lod);
        REQUIRE_FALSE(mesh.empty());
        const auto exposed=[&](const Vertex& v) {
            const auto q=site.local(v.pos,glm::dvec2(0));
            return q.z>store::depth+.001f || q.y>site.rim+1.01f;
        };
        CHECK(std::none_of(mesh.begin(),mesh.end(),exposed));
    }
}

TEST_CASE("armoury: reserve only a wide court and keep the stair cut in its cell") {
    auto p=sampleShop();
    REQUIRE(store::fits(p));
    p.outline.tilt=8;
    CHECK_FALSE(store::fits(p));
    p.outline.tilt=17;
    p.outline.shape=town::Profile::RearWing;
    CHECK_FALSE(store::fits(p));
    p=sampleShop();
    p.centre={2,2};
    CHECK_FALSE(store::fits(p));
    p=sampleShop();
    p.base+=3.f;
    CHECK_FALSE(store::fits(p));
    p=sampleShop();
    p.footprint.max.y=0.f;
    CHECK_FALSE(store::fits(p));
}

TEST_CASE("armoury: walk down from the alley, buy at the counter and climb the flight back") {
    for (bool far:{false,true}) {
        CAPTURE(far);
        const auto p=sampleShop();
        auto s=store::locate(p);
        s.lip=far ? 4.12f : 3.25f;
        s.rim=s.lip+.16f;
        s.steps=int(std::ceil(s.lip/.19f));
        gen::CellColliders floor;
        if (far) floor.cell={-11742,8842};
        const auto origin=grid::cellOrigin(floor.cell);
        store::collide(floor.boxes,s);
        for (const auto& b:floor.boxes) CHECK(glm::all(glm::greaterThan(b.half,glm::vec3(0.f))));
        floor.boxes.push_back({s.point({-store::halfRun-2.f,s.lip-.16f,-.95f}),{2,.11f,1.36f},p.forward});
        phys::World world;
        world.addStatic(floor);
        phys::Player player(world,s.world({-4.9f,s.lip+.05f,-.98f},origin));
        auto local=[&]{return s.local(player.position(),origin);};
        auto step=[&](glm::vec2 m) {
            player.step({.move=m,.walk=true},phys::World::kStep);
            world.step();
        };
        auto walk=[&](int axis,float target) {
            const float sign=glm::sign(target-local()[axis]);
            for (int i=0;i<720;++i) {
                if ((target-local()[axis])*sign<=.02f) {
                    for (int j=0;j<20;++j) step({});
                    return true;
                }
                step(sign*(axis==0 ? s.side() : s.front));
            }
            const auto v=local();
            MESSAGE("Stopped at ",v.x,", ",v.y,", ",v.z," relative to the shop floor");
            return false;
        };
        CHECK_FALSE(s.inside(local()));
        REQUIRE(walk(0,2.38f));
        CHECK(std::abs(local().y)<.05f);
        CHECK(s.inside(local()));
        CHECK_FALSE(s.counter(local()));
        REQUIRE(walk(2,1.91f));
        REQUIRE(walk(0,.1f));
        CHECK(s.counter(local()));
        CHECK(s.inside(local()));
        for (int j=0;j<90;++j) step(s.front);
        CHECK(local().z<2.96f);
        REQUIRE(walk(2,1.65f));
        REQUIRE(walk(0,2.34f));
        REQUIRE(walk(2,-.91f));
        REQUIRE(walk(0,-4.25f));
        CHECK(std::abs(local().y-s.lip+.05f)<.052f);
        CHECK_FALSE(s.inside(local()));
        for (int lod:{0,1}) {
            std::vector<Vertex> v;
            store::draw(v,s,lod);
            REQUIRE(v.size()>900);
            CHECK(v.size()%3==0);
            int bad=0;
            for (const auto& q:v)
                if (!std::isfinite(glm::length(q.pos)) || !std::isfinite(glm::length(q.normal)) ||
                    std::abs(glm::length(q.normal)-1.f)>.003f) ++bad;
            CHECK(bad==0);
        }
    }
}

TEST_CASE("armoury: crossing preview faces keep correct depth through a turn") {
    using namespace weapons::shop;
    const std::array<glm::vec2,3> shape{{{-.7f,-.35f},{0,.4f},{.7f,-.35f}}};
    std::array<Triangle,2> faces{{{shape,{-1.f,0.f,1.f},{1,0,0}},{shape,{0,0,0},{0,1,0}}}};
    Raster raster;
    for (int pass=0;pass<2;++pass) {
        bool red=false,green=false,wrong=false;
        raster.draw(faces,320,[&](float a,float b,float,float,glm::u8vec4 ink) {
            if (b<.48f) { green=true; wrong|=ink.r>0; }
            if (a>.52f) { red=true; wrong|=ink.g>0; }
        });
        CHECK(red);
        CHECK(green);
        CHECK_FALSE(wrong);
        std::swap(faces[0],faces[1]);
    }
}

TEST_CASE("armoury: real model previews fit the counter and wall rack") {
    using namespace weapons;
    shop::Preview preview;
    shop::Raster raster;
    std::array<int,kCount> rack{};
    std::vector<Draw> displays;
    const auto site=store::locate(sampleShop());
    const glm::dvec2 origin(4348930,-113996);
    const std::vector<store::Site> counters{site};
    const auto eye=site.world({1.f,1.65f,2.f},origin);
    REQUIRE(shop::nearest(counters,origin,eye)==&counters.front());
    CHECK_FALSE(shop::nearest(counters,origin,eye+glm::dvec3(0,20,0)));
    CHECK_FALSE(shop::nearest(counters,origin,eye+glm::dvec3(100,0,0)));
    shop::display(displays,site,origin);
    REQUIRE(displays.size()==shop::count);
    for (const auto& model:displays) {
        const auto id=model.id;
        CAPTURE(spec(id).name);
        ++rack[int(id)];
        CHECK(site.inside(site.local(model.at,origin)));
        for (const auto time:{0.f,2.f,6.6f}) {
            const auto& mesh=preview.project(id,time);
            REQUIRE(mesh.size()>=10);
            float maxEdge=0.f;
            bool valid=true;
            for (const auto& t:mesh) {
                if (!std::isfinite(glm::length(t.colour))) valid=false;
                for (auto z:t.depth) if (!std::isfinite(z)) valid=false;
                for (auto v:t.points) {
                    const float edge=std::max(std::abs(v.x),2.f*std::abs(v.y));
                    if (!std::isfinite(edge)) valid=false;
                    maxEdge=std::max(maxEdge,edge);
                }
            }
            int rows=0;
            float area=0.f;
            raster.draw(mesh,464,[&](float x0,float x1,float y0,float y1,glm::u8vec4 ink) {
                ++rows;
                if (!ink.a || x0<0.f || x0>=x1 || x1>1.f || y0<0.f || y0>=y1 || y1>.5f) valid=false;
                area+=(x1-x0)*(y1-y0);
            });
            CHECK(area>.008f);
            CHECK(rows<13500);
            CHECK(valid);
            CHECK(maxEdge>.83f);
            CHECK(maxEdge<.88f);
        }
    }
    for (int i=0;i<kCount;++i) CHECK(rack[i]==!spec(Id(i)).melee());
}

TEST_CASE("armoury: walk in from a generated court and buy only within reach" * doctest::test_suite("full")) {
    const auto& plan=plan42();
    auto visit=weapons::shop::sample(plan);
    REQUIRE(visit);
    const auto q=visit->approach();
    const auto cell=grid::cellAt(q.x,q.z);
    const auto origin=grid::cellOrigin(cell);
    town::MapFuel map;
    const auto step=visit->site.world({store::start,0,-.5f*store::width},origin);
    const glm::dvec2 entrance{step.x,step.z};
    for (double range:{96.,420.,100.}) {
        const auto update=[&]{ map.visible(plan,entrance,glm::dvec2(range)); };
        update();
        for (int i=0;i<6000 && !map.ready();++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
            update();
        }
        REQUIRE(map.ready());
        const auto atShop=[&](auto at){ return glm::length(at-entrance)<.01; };
        CHECK(std::count_if(map.gunshops().begin(),map.gunshops().end(),atShop)==1);
    }
    for (int lod:{0,1,2}) {
        const auto mesh=damagedCell(plan,cell,lod,{});
        const auto eye=visit->site.world({0.f,1.65f,2.f},origin);
        const auto* mount=weapons::shop::nearest(mesh.mesh.counters,origin,eye);
        if (lod==2) { CHECK_FALSE(mount); continue; }
        REQUIRE(mount);
        CHECK(glm::distance(mount->at,visit->site.at)<.01f);
        CHECK(mount->floor==doctest::Approx(visit->site.floor));
    }
    const auto plants=gen::plantCell(plan,cell,0);
    int courts=0,blades=0,covered=0;
    for (const auto& plot:gen::planCell(plan,cell)) {
        const auto ring=gen::parcel::pavingRing(plot);
        if (!ring.count) continue;
        if (store::fits(plot)) {
            ++courts;
            const auto back=plot.footprint.min.y;
            CHECK(ring.contains({0,back-.5f*store::width}));
        }
        const glm::vec2 side(plot.forward.y,-plot.forward.x);
        for (const auto& g:plants.groups) {
            if (!gen::isGrass(g.model) || g.model==gen::Model::Reeds) continue;
            for (auto k=g.first;k<g.first+g.count;++k) {
                ++blades;
                const auto p=plants.data[k].pos;
                const auto d=glm::vec2(p.x,p.z)-plot.centre;
                if (ring.contains({glm::dot(d,side),glm::dot(d,plot.forward)},-1.f)) ++covered;
            }
        }
    }
    CAPTURE(blades);
    CHECK(courts>0);
    CHECK(covered==0);
    const auto f=visit->site.front;
    Camera camera;
    Play play(plan,nullptr);
    play.spawn({q.x,q.z},std::atan2(f.x,-f.y));
    for (int i=0;i<6000 && !play.settled();++i) {
        play.update({}, {}, 1.f/60.f, camera);
        std::this_thread::sleep_for(std::chrono::milliseconds(6));
    }
    REQUIRE(play.settled());
    const auto local=[&]{return visit->site.local(play.travelPosition(),visit->origin);};
    CHECK_FALSE(play.buyWeapon(weapons::Id::Pistol));
    for (int i=0;i<630;++i) {
        phys::PlayerInput step;
        if (visit->walk(play.travelPosition(),step)) break;
        play.update(step,{},1.f/60.f,camera);
    }
    const auto end=local();
    INFO("Court at ",q.x,", ",q.z," leg ",visit->leg," stopped at ",end.x,", ",end.y,", ",end.z);
    REQUIRE(visit->leg==3);
    REQUIRE(play.inArmoury(true));
    REQUIRE(play.insideBuilding());
    CHECK(play.firstPerson());
    for (auto id:weapons::shop::stock) {
        REQUIRE(play.buyWeapon(id));
        CHECK(play.inventory().selected()==id);
        CHECK(play.inventory().ammo(id)==weapons::spec(id).pickupAmmo);
    }
    const auto go=[&](glm::vec2 m,int axis,float sign,float limit) {
        for (int i=0;i<300 && local()[axis]*sign<limit*sign;++i)
            play.update({.move=m,.walk=true},{},1.f/60.f,camera);
        for (int i=0;i<12;++i) play.update({},{},1.f/60.f,camera);
        return local()[axis]*sign>=limit*sign-.05f;
    };
    REQUIRE(go(visit->site.side(),0,1,2.25f));
    REQUIRE(go(-f,2,-1,-.97f));
    CHECK_FALSE(play.buyWeapon(weapons::Id::HeavyPistol));
    REQUIRE(go(-visit->site.side(),0,-1,-4.13f));
    CHECK_FALSE(play.insideBuilding());
    CHECK_FALSE(play.inArmoury());
    CHECK(local().y>visit->site.lip-.3f);
}

TEST_CASE("armoury: counter stocks every ranged weapon, switches selection and refills") {
    weapons::Inventory inv;
    int count=0;
    for (int i=0;i<weapons::kCount;++i) {
        const auto id=weapons::Id(i);
        if (weapons::spec(id).melee()) {
            CHECK_FALSE(inv.purchase(id));
            continue;
        }
        REQUIRE(inv.purchase(id));
        CHECK(inv.selected()==id);
        CHECK(inv.owns(id));
        CHECK(inv.ammo(id)==weapons::spec(id).pickupAmmo);
        ++count;
    }
    CHECK(count==10);
    REQUIRE(inv.purchase(weapons::Id::Pistol));
    inv.update(2.f,false);
    CHECK_FALSE(inv.fire(true)); // Held trigger on a semi-automatic.
    REQUIRE(inv.fire(false));
    CHECK(inv.ammo(weapons::Id::Pistol)<weapons::kNormalAmmo);
    REQUIRE(inv.purchase(weapons::Id::HeavyPistol));
    REQUIRE(inv.purchase(weapons::Id::Pistol));
    CHECK(inv.selected()==weapons::Id::Pistol);
    CHECK(inv.ammo(weapons::Id::Pistol)==weapons::kNormalAmmo);
    CHECK_FALSE(inv.purchase(weapons::Id::Count));
}
}
