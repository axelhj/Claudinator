#include "beach_planes.hpp"
#include "gen/aircraft.hpp"
#include "gen/airfield.hpp"
#include "mesh_checks.hpp"
#include "planes.hpp"
#include "shared_plan.hpp"

#include <doctest.h>

TEST_CASE("beach planes have a compact high wing, a working prop and fixed gear") {
    constexpr auto craft = gen::Craft::Ultralight;
    const auto spec = gen::craftSpec(craft);
    CHECK(spec.wingHalf.x * 2.f < 8.f);
    CHECK(spec.vTakeoff < 20.f);
    CHECK_FALSE(gen::armed(craft));
    for (const auto& mesh : {gen::craftBody(craft),gen::craftBody(craft,true),gen::craftProp(craft),gen::craftGear(craft)}) {
        REQUIRE_FALSE(mesh.empty());
        mesh_checks::checkValid(mesh,.3f);
    }
}

TEST_CASE("beach planes appear regularly along the home coast and leave clear sand for takeoff") {
    const auto& plan=plan42();
    std::vector<glm::dvec3> sites;
    for (int z=-5;z<=5;++z) for (int x=-5;x<=5;++x) {
        const auto site=town::beachPlane(plan,{x,z});
        if (!site) continue;
        CAPTURE(x);
        CAPTURE(z);
        const auto at=site->position;
        const glm::dvec2 start(at.x,at.z);
        CHECK(plan.island().ground(start)==doctest::Approx(at.y));
        CHECK(glm::length(site->heading)==doctest::Approx(1.));
        for (double d=0.;d<=town::kBeachRoll;d+=3.) {
            const auto p=start+d*site->heading;
            CHECK(plan.island().ground(p)>.7);
            CHECK(plan.island().ground(p)<1.8);
            CHECK_FALSE(plan.waterReserved(p));
            CHECK_FALSE(plan.onHarbour(p));
            CHECK_FALSE(plan.onAirfield(p));
        }
        sites.push_back(at);
    }
    REQUIRE(sites.size()>=5);
    double total=0.;
    for (const auto p : sites) {
        double nearest=1e9;
        for (const auto q : sites) if (p!=q) nearest=std::min(nearest,glm::distance(p,q));
        CHECK(nearest>500.);
        total+=nearest;
    }
    CHECK(total/sites.size()>700.);
    CHECK(total/sites.size()<1500.);
}

TEST_CASE("beach planes stream, board from the sand and fly without a runway") {
    const auto& plan=plan42();
    phys::World world;
    Planes planes(world,plan);
    std::vector<AircraftDraw> parked;
    planes.spectator(1.,{0.,2.,0.},parked);
    const auto found=std::find_if(parked.begin(),parked.end(),[](const auto& draw) {
        return draw.craft==gen::Craft::Ultralight && glm::length(draw.origin)<1500.;
    });
    REQUIRE(found!=parked.end());
    const auto home=found->origin;
    planes.update(home,[](auto) { return false; });
    CHECK_FALSE(planes.enter(home));
    planes.update(home,[](auto) { return true; });
    REQUIRE(planes.enter(home));
    REQUIRE(planes.flown()->craft()==gen::Craft::Ultralight);
    const auto step=[&](phys::FlightInput input) {
        planes.setInput(input);
        planes.fly(phys::World::kStep);
        world.step();
        planes.afterStep();
    };
    for (int i=0;i<180;++i) step({});
    auto* a=planes.flown();
    REQUIRE(a->onGround());
    CHECK(glm::length(a->velocity())<.2f);
    const auto exit=planes.leave();
    REQUIRE(exit.has_value());
    REQUIRE(planes.enter(*exit));
    for (int i=0;i<600 && a->onGround();++i)
        step({.throttle=1.f,.pitch=glm::length(a->velocity())>.9f*a->spec().vTakeoff ? 1.f : 0.f});
    REQUIRE_FALSE(a->onGround());
    const auto roll=glm::distance(a->precisePosition(),home);
    MESSAGE("Ultralight lifted off after ",roll," m");
    CHECK(roll<town::kBeachRoll);
    for (int i=0;i<150;++i) step({.pitch=.22f});
    CHECK_FALSE(a->crashed());
    CHECK(a->altitude()>5.f);

    // Rebuilding the nearby beach list must not respawn the one being flown.
    parked.clear();
    planes.spectator(1.,home+glm::dvec3(12000.,0.,0.),parked);
    parked.clear();
    planes.spectator(1.,home,parked);
    CHECK(std::none_of(parked.begin(),parked.end(),[&](const auto& draw) {
        return glm::distance(draw.origin,home)<1.;
    }));
}

TEST_CASE("remote rescue pad has a collision deck and a usable helicopter" * doctest::test_suite("full")) {
    const auto& plan=plan42();
    const auto& land=plan.island();
    std::optional<town::CountryPad> pad;
    const auto centre=town::layoutAt(land.mainCentre()-land.beachDir()*1164000.);
    for (int z=-14;z<=14 && !pad;++z) for (int x=-14;x<=14 && !pad;++x)
        pad=plan.countryPad(centre+glm::ivec2(x,z));
    REQUIRE(pad);
    CAPTURE(pad->centre.x);
    CAPTURE(pad->centre.y);
    const auto village=plan.countryVillage(town::layoutAt(pad->entry));
    REQUIRE(village);
    REQUIRE_FALSE(village->hoods.empty());
    CHECK(village->hoods.front().centre==pad->entry);
    CHECK(village->plots.size()<15);
    CHECK_FALSE(plan.countryRoads(pad->entry-.1,pad->entry+.1).roads.empty());
    for (const auto& lot:village->plots) CHECK_FALSE(pad->covers(lot.centre));
    const auto p=pad->centre;
    const auto cell=grid::cellAt(p.x,p.y);
    std::vector<Vertex> mesh;
    gen::addAirfields(mesh,plan,cell,0);
    mesh_checks::checkValid(mesh,.3f);
    gen::CellColliders floor;
    floor.cell=cell;
    gen::airfieldBoxes(floor.boxes,plan,cell);
    REQUIRE(floor.boxes.size()>=6);
    CHECK(floor.boxes.front().centre.y+floor.boxes.front().half.y==doctest::Approx(pad->top).epsilon(.0001));
    phys::World world;
    world.addStatic(floor);
    Planes planes(world,plan);
    const glm::dvec3 focus(p.x,pad->top,p.y);
    std::vector<AircraftDraw> parked;
    planes.spectator(1.f,focus,parked);
    CHECK(std::count_if(parked.begin(),parked.end(),[&](const auto& draw) {
        return draw.craft==gen::Craft::Heli && glm::distance(draw.origin,focus)<.1;
    })==1);
    planes.update(focus,[](auto){return false;});
    CHECK_FALSE(planes.enter(focus));
    planes.update(focus,[](auto){return true;});
    REQUIRE(planes.enter(focus));
    CHECK(planes.flown()->craft()==gen::Craft::Heli);
}
