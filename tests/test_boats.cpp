#include "boats.hpp"
#include "gen/cell.hpp"
#include "district_junctions.hpp"
#include "river_boats.hpp"
#include "shared_plan.hpp"
#include "province_survey.hpp"
#include "mesh.hpp"
#include "boat_physics.hpp"
#include "sea.hpp"

#include <doctest.h>
#include <algorithm>

TEST_CASE("rain and winter amplify open sea motion for both boats and swimmers") {
    const glm::dvec2 at(-3215500.5,1243500.);
    const auto calm=sea::swellScale({});
    CHECK(calm==1.f);
    for (auto sky:{glm::vec4(0,1,.95f,0),glm::vec4(1,0,.4f,0),glm::vec4(1,0,.95f,1)}) {
        const auto scale=sea::swellScale(sky);
        CHECK(scale>1.3f);
        for (int i=0;i<24;++i) {
            const sea::Waves waves(float(i),scale);
            const auto pose=sea::boatAt(gen::BoatKind::Motor,33,at,{0.,1.},waves);
            CHECK(pose.origin.y==doctest::Approx(sea::height(at,float(i))*scale));
        }
    }
}

namespace {

void simulate(phys::World& world, phys::Boat& boat, const phys::DriveInput& in, float& clock, int steps) {
    for (int i = 0; i < steps; ++i) {
        boat.step(in, clock);
        world.step();
        boat.afterStep();
        clock += phys::World::kStep;
    }
}

}              

TEST_CASE("a motorboat floats, reaches cruising speed and turns under thrust") {
    phys::World world;
    float seconds = 0.0f;
    phys::Boat boat(world, gen::BoatKind::Motor, {0, 0, 0}, 0.0f);
    simulate(world, boat, {}, seconds, 360);
    CHECK(boat.body(1.0f)[1].y > 0.98f);
    CHECK(std::abs(boat.position().y - sea::height({boat.position().x, boat.position().z}, seconds)) < 0.19f);
    simulate(world, boat, {.throttle = 1.0f}, seconds, 1200);
    CHECK(glm::length(boat.velocity()) > 10.0f);
    CHECK(glm::length(boat.velocity()) < 14.0f);
    const auto heading = boat.forward();
    simulate(world, boat, {.throttle = 1.0f, .steer = 0.8f}, seconds, 240);
    CHECK(glm::dot(boat.forward(), heading) < 0.80f);
    CHECK(boat.motorThrottle() == 1.0f);
    simulate(world, boat, {}, seconds, 1);
    CHECK(glm::length(boat.velocity()) > 5.0f);
    CHECK(boat.motorThrottle() == 0.0f);
    simulate(world, boat, {.throttle = -1.0f}, seconds, 1);
    CHECK(boat.motorThrottle() == -0.32f);
}

TEST_CASE("motorboat trim: full throttle across wave headings keeps the deck above water") {
    const auto& harbours=plan42().harbours();
    const auto berth=std::find_if(harbours.begin(),harbours.end(),[](const auto& h){return !h.terminal();});
    REQUIRE(berth!=harbours.end());
    const auto slip=sea::slip(*berth,gen::BoatKind::Motor);
    const auto heading=std::atan2(berth->sea.x,berth->sea.y);
    phys::World world;
    for (bool moving : {false,true}) {
        int flips=0;
        float lowest=1.f,first=1.f;
        for (int i=0;i<16;++i) {
            const float yaw=float(heading+i*.392699081698724);
            float seconds=moving ? i*.8f : 0.f;
            phys::Boat boat(world,gen::BoatKind::Motor,{slip.x,sea::height(slip,seconds),slip.y},yaw);
            // Run straight for 30 s, then take crests across the beam
            // during a sequence of turns at cruising speed.
            for (int j=0;j<2400;++j) {
                const float steer=j<1800 ? 0.f : .78f*std::sin((j-1800)*.02f);
                boat.step({.throttle=1.f,.steer=steer},seconds);
                world.step();
                boat.afterStep();
                if (moving) seconds+=phys::World::kStep;
                const auto up=boat.body(1.f)[1].y;
                if (i==0) first=std::min(first,up);
                lowest=std::min(lowest,up);
                if (up<0.f) { ++flips; break; }
                if (j==1799) CHECK(glm::length(boat.velocity())>9.f);
            }
        }
        MESSAGE("Moving sea "<<moving<<", overturned "<<flips<<" / 16 headings, worst up "<<lowest<<", marina up "<<first);
        CHECK(flips==0);
        CHECK(lowest>.9f);
    }
}

TEST_CASE("a moored sailboat follows waves with precise positions far from origin") {
    phys::World world;
    const glm::dvec2 berth(470000.123, -200000.234);
    const glm::dvec3 start(berth.x, 0.0, berth.y);
    phys::Boat boat(world, gen::BoatKind::Sail, start, 0.0f);
    CHECK(glm::distance(boat.precisePosition(), start) < 1e-6);
    float clock = 0.0f;
    float low = 1.0f, high = -1.0f;
    for (int i = 0; i < 420; ++i) {
        boat.moor(berth, {0, 1});
        simulate(world, boat, {.brake = true}, clock, 1);
        low = std::min(low, boat.position().y);
        high = std::max(high, boat.position().y);
    }
    const auto p = boat.precisePosition();
    CHECK(glm::distance(glm::dvec2(p.x, p.z), berth) < 0.1);
    CHECK(high - low > 0.09f);
}

TEST_CASE("a boat comes to rest when it runs up onto a sloping beach") {
    phys::World world;
    gen::CellColliders beach{};
    beach.triangles = {{-100, -2, 20}, {-100, 2.5f, 40}, {100, 2.5f, 40},
                       {-100, -2, 20}, {100, 2.5f, 40}, {100, -2, 20}};
    world.addStatic(beach);
    float seconds = 0.0f;
    phys::Boat boat(world, gen::BoatKind::Motor, {12, 0, 0}, 0.0f);
    simulate(world, boat, {.throttle = 1.0f}, seconds, 900);
    CHECK(boat.position().z > 20.0f);
    CHECK(boat.position().z < 39.0f);
    CHECK(glm::length(boat.velocity()) < 2.0f);
    CHECK(boat.position().y > 0.3f);
}

TEST_CASE("the sailboat gains speed with the wind and stalls into it") {
    phys::World world;
    float seconds = 0.0f;
    phys::Boat downwind(world, gen::BoatKind::Sail, {0, 0, 0}, 0.35f);
    simulate(world, downwind, {}, seconds, 650);
    CHECK(glm::length(downwind.velocity()) > 2.5f);
    CHECK(std::abs(downwind.sailAngle()) > 0.01f);
    phys::Boat upwind(world, gen::BoatKind::Sail, {0, 0, 80}, -2.1f);
    simulate(world, upwind, {}, seconds, 650);
    CHECK(glm::length(upwind.velocity()) < 0.5f);
}

TEST_CASE("right steering turns the bow to starboard going forward and to port backing up") {
    for (const float speed : {-4.0f, 8.0f}) {
        phys::World world;
        float seconds = 0.0f;
        phys::Boat boat(world, gen::BoatKind::Motor, {0, 0, 0}, 0.0f, {0, 0, speed});
        simulate(world, boat, {.throttle = speed > 0.0f ? 1.0f : -1.0f, .steer = 0.8f}, seconds, 32);
        CHECK(boat.forward().x * speed < 0.0f);
    }
}

TEST_CASE("a fast boat can clear a wave crest and make contact again") {
    phys::World world;
    float seconds = 0.0f;
    const auto size = gen::boatSize(gen::BoatKind::Motor);
    phys::Boat boat(world, gen::BoatKind::Motor, {0, 0, 0}, 0.0f, {0, 0, 11});
    bool airborne = false, landed = false;
    float highest = -1.0f;
    for (int step = 0; step < 1800 && !landed; ++step) {
        simulate(world, boat, {.throttle = 1.0f}, seconds, 1);
        const auto rotation = glm::mat3(boat.body(1.0f));
        float clearance = 1.0f;
        for (const float x : {-.33f, .33f})
            for (const float z : {-.35f, .35f}) {
                const auto arm = rotation * glm::vec3(x * size.beam, -size.draft * .65f, z * size.length);
                const auto p = boat.precisePosition() + glm::dvec3(arm);
                clearance = std::min(clearance, float(p.y) - sea::height({p.x, p.z}, seconds));
            }
        highest = std::max(highest, clearance);
        airborne = airborne || clearance > .02f;
        landed = airborne && clearance < -.03f;
    }
    CAPTURE(highest);
    CHECK(airborne);
    CHECK(landed);
}

TEST_CASE("ocean rings stay on world nodes during motion and render-origin crossings") {
    for (double offset : {0., -3304960., 4100096.}) {
        for (int i=-520; i<520; ++i) {
            glm::dvec2 eye(offset+i*.55,offset-i*.29);
            const auto origin=glm::floor(eye/256.)*256.;
            const auto grid=sea::oceanGrid(origin,glm::vec2(eye-origin));
            const auto other=sea::oceanGrid(origin+256.,glm::vec2(eye-origin-256.));
            for (int level=0; level<sea::kOceanLevels; ++level) {
                const glm::dvec2 centre=origin+glm::dvec2(grid[level]);
                const double step=double(1<<level);
                CHECK(centre==origin+256.+glm::dvec2(other[level]));
                CHECK(glm::mod(centre,2.*step)==glm::dvec2(0.));
                if (!level) continue;
                const auto shift=glm::dvec2(grid[level].z,grid[level].w);
                CHECK(centre+shift*step==origin+glm::dvec2(grid[level-1]));
                CHECK(glm::all(glm::lessThanEqual(glm::abs(shift),glm::dvec2(1.))));
            }
        }
    }
}

static void checkRiverAccess(const town::Plan& plan,const town::RiverSite& site) {
    const auto& net=plan.roads();
    const auto p=site.meadow();
    const auto view=plan.roadsNear(p-76.,p+76.);
    const auto lane=std::find_if(view.roads.begin(),view.roads.end(),[&](const auto& ref) {
        const auto& r=*ref.road;
        return ref.seedId<net.roads.size() && r.dirt && r.deadEnd &&
               glm::distance(r.pts.back(),p)<150. && glm::dot(r.pts.back()-p,site.front)<0.;
    });
    REQUIRE(lane!=view.roads.end());
    REQUIRE(plan.roadHasAccess(lane->seedId));
    const auto& path=lane->road->pts;
    REQUIRE(path.size()>2);
    for (const auto q:path) {
        CHECK_FALSE(plan.waterReserved(q,4.));
        CHECK_FALSE(plan.nearRail(q,12.));
    }
    const auto gate=path.front();
    const auto roads=plan.roadsNear(gate-5.,gate+5.);
    const auto linked=std::any_of(roads.roads.begin(),roads.roads.end(),[&](const auto& ref) {
        const auto& r=*ref.road;
        if (ref.road==lane->road || !plan.roadHasAccess(ref.seedId) || r.slip || r.highwayRoute()) return false;
        return std::find(r.pts.begin(),r.pts.end(),gate)!=r.pts.end() && town::atGrade(net,ref.seedId,gate);
    });
    CHECK(linked);
    CHECK_FALSE(plan.countryVillage(town::layoutAt(p)));
}

static void checkRiverCottages(const town::Plan& plan) {
    int houses=0,clusters=0;
    for (const auto& site:plan.riverSites()) {
        const auto centre=site.meadow();
        const auto front=site.front;
        const auto near=grid::cellAt(centre.x,centre.y);
        int n=0;
        for (int j=-1;j<=1;++j) for (int i=-1;i<=1;++i) {
            const grid::CellCoord cell{near.x+i,near.z+j};
            for (const auto& p:gen::planCell(plan,cell)) if (p.riverside) {
                ++n;
                const auto at=grid::cellOrigin(cell)+glm::dvec2(p.centre);
                const auto water=plan.island().watershed().sample(at);
                REQUIRE(water);
                CHECK(water->signedBankDistance>=28.99);
                CHECK(p.footing>water->surface);
                CHECK_FALSE(plan.farmland(at));
                CHECK(glm::dot(front,glm::dvec2(p.forward))>.97);
                CHECK(p.model().villa.facade.floors<=2);
            }
        }
        if (plan.frame().streaming) {
            CAPTURE(centre.x);
            CAPTURE(centre.y);
            checkRiverAccess(plan,site);
            CHECK(n>=3);
        }
        clusters+=n>=3;
        houses+=n;
    }
    MESSAGE(houses," cottages in ",clusters," clusters");
    CHECK(clusters>=(plan.frame().streaming ? 4 : 2));
}

TEST_CASE("river village cottages face the channel on dry pads reserved from crops") {
    checkRiverCottages(plan42());
}

TEST_CASE("river village cottages also occupy streamed tributaries" * doctest::test_suite("full")) {
    checkRiverCottages(town::Plan(town::province::startingWindow(town::planet(42).front())));
}

TEST_CASE("broad river traffic, moorings and villages use the actual river course") {
    const auto& plan = plan42();
    const auto& land = plan.island();
    const auto fleet = sea::riverFleet(plan);
    int villages = 0;
    for (const auto& t : plan.towns()) {
        if (!t.continental || !t.village || plan.hoods()[t.firstHood].reach != 218.) continue;
        ++villages;
        CHECK_FALSE(plan.waterReserved(t.centre,190.));
        bool near = false;
        for (const auto& r : land.watershed().reaches())
            if (glm::distance(t.centre,r.from.position) < 336.+r.from.halfWidth) near = true;
        CHECK(near);
    }
    MESSAGE(villages << " river villages, " << fleet.berths.size() << " berths, " << fleet.runs.size() << " runs");
    CHECK(villages >= 3);
    CHECK(fleet.runs.size() >= 5);
    for (const auto& run : fleet.runs) {
        CHECK(run.path.front()==run.path.back());
        for (double d=0.;d<run.arc.back();d+=3.) {
            const auto p = run.at(d);
            const auto water = land.inlandWaterLevel(p);
            REQUIRE(water);
            CHECK(*water - land.ground(p) > gen::boatSize(run.kind).draft);
        }
    }
    phys::World world;
    sea::Boats boats(world,plan);
    for (auto k : {gen::BoatKind::Fishing,gen::BoatKind::Rowboat,gen::BoatKind::Transport}) {
        const auto b = std::find_if(fleet.berths.begin(),fleet.berths.end(),[&](const auto& m){return m.kind==k;});
        REQUIRE(b!=fleet.berths.end());
        const auto level = land.inlandWaterLevel(b->at);
        REQUIRE(level);
        const glm::dvec3 start(b->at.x,*level,b->at.y);
        boats.stream(b->at,0);
        REQUIRE(boats.enter(start,0));
        CHECK(boats.driven()->kind()==k);
        CHECK(glm::distance(boats.driven()->precisePosition(),start)<.01);
        for (int i=0;i<240;++i) {
            boats.step({.throttle=1.f}, i*phys::World::kStep);
            world.step();
            boats.afterStep(i*phys::World::kStep);
        }
        CHECK(glm::length(boats.driven()->velocity())>.25f);
        CHECK(std::abs(boats.driven()->precisePosition().y-*level)<.3);
        boats.abandon();
        for (int lod : {0,1,2}) {
            std::vector<Vertex> vertices;
            MeshBuilder mesh(vertices);
            gen::addBoat(mesh,k,3,lod,false,false);
            const auto aboard = [&](Material m) {
                return std::any_of(vertices.begin(),vertices.end(),[&](const auto& v){return v.material==std::uint32_t(m);});
            };
            CHECK_FALSE(aboard(Material::Skin));
            vertices.clear();
            gen::addBoat(mesh,k,3,lod,false,true);
            CHECK(aboard(Material::Skin));
            CHECK(aboard(Material::Denim));
            CHECK_FALSE(vertices.empty());
            for (const auto& v : vertices) REQUIRE(std::isfinite(glm::length(v.pos)));
        }
    }
}

TEST_CASE("the mainsail and boom rotate about the mast while the jib stays on the hull") {
    std::vector<Vertex> whole, fixed, moving;
    MeshBuilder boat(whole), hull(fixed), sail(moving);
    gen::addBoat(boat, gen::BoatKind::Sail, 42, 1);
    gen::addBoat(hull, gen::BoatKind::Sail, 42, 1, false, false, &sail);
    CHECK(whole.size() == fixed.size() + moving.size());
    const auto cloth=[](const Vertex& v) { return v.material == unsigned(Material::Cloth); };
    CHECK(std::count_if(fixed.begin(), fixed.end(), cloth) == 6);
    CHECK(std::count_if(moving.begin(), moving.end(), cloth) == 6);
    REQUIRE(moving.size() > 6);
    const auto body = glm::rotate(glm::mat4(1), .25f, glm::vec3(0,0,1));
    const auto pose = gen::sailPose(body, .6f);
    const glm::vec4 pivot(gen::kMast, 1);
    CHECK(glm::length(pose*pivot-body*pivot) < 1.e-5f);
    const glm::vec4 end(0,2,-2.33f,1);
    CHECK((pose*end).x < (body*end).x - 1.f);
}

TEST_CASE("a rowboat in a low pond holds the inland waterline through changing swell") {
    terrain::Island land(42);
    terrain::Pond pond;
    pond.half={60.,50.};
    pond.surface=1.f;
    pond.depth=4.f;
    land.setPonds({pond});
    phys::World world;
    phys::Boat boat(world,gen::BoatKind::Rowboat,{0.,1.,0.},0.f);
    for (int i=0;i<360;++i) {
        boat.step({},i*phys::World::kStep,&land);
        world.step();
        boat.afterStep();
    }
    CHECK(boat.position().y==doctest::Approx(1.).epsilon(.01));
}
