#include "air_round.hpp"
#include "gen/airfield.hpp"
#include "gen/cell.hpp"
#include "gen/colliders.hpp"
#include "gen/weapon.hpp"
#include "mesh_checks.hpp"
#include "people.hpp"
#include "play.hpp"
#include "shared_plan.hpp"
#include "road_components.hpp"

#include <doctest.h>

#include <algorithm>
#include <chrono>
#include <thread>

TEST_CASE("air rounds inherit velocity, drop, lose energy and stop receiving thrust") {
    const glm::dvec3 origin(4700000.2, 540., -1400000.1);
    auto cannon = weapons::AirRound::launch(origin, {0, 0, 1}, {}, weapons::AirWeapon::Cannon);
    auto missile = weapons::AirRound::launch(origin, {0, 0, 1}, {20, 0, 100}, weapons::AirWeapon::Missile);
    CHECK(cannon.joules() == weapons::AirRound::kMuzzleEnergy);
    CHECK(missile.velocity.x == 20.);
    CHECK(missile.velocity.z > 100.);
    const auto run = [](auto& r, int n) { for (int i = 0; i < n; ++i) r.advance(1. / 120.); };
    run(cannon, 120);
    const auto first = cannon.joules();
    CHECK(first < weapons::AirRound::kMuzzleEnergy);
    CHECK(cannon.position.y < origin.y - 3.);
    CHECK(cannon.position.z > origin.z + 500.);
    run(cannon, 120);
    CHECK(cannon.joules() < first);
    CHECK(cannon.position.y < origin.y - 12.);
    run(cannon, 160);
    CHECK_FALSE(cannon.alive());
    run(missile, 360);
    CHECK(missile.velocity.z > 500.);
    const auto burnout = missile.velocity.z;
    run(missile, 120);
    CHECK(missile.velocity.z < burnout);
    run(missile, 260);
    CHECK_FALSE(missile.alive());
}

TEST_CASE("cache weapons refill to capacity and the field pack tracks live military rounds") {
    using weapons::Id;
    weapons::Inventory inv;
    CHECK(inv.ammo(Id::Pistol) == 600);
    for (const auto id : {Id::Pistol, Id::HeavyPistol, Id::Compact, Id::Machine, Id::Pump, Id::Auto}) {
        inv.receive(id);
        CHECK(inv.ammo(id) == 600);
        CHECK_FALSE(inv.carriesBag());
    }
    inv.receive(Id::Rocket);
    REQUIRE(inv.carriesBag());
    for (int i = 0; i < 3000; ++i) {
        inv.update(1.f, false);
        REQUIRE(inv.fire(false));
    }
    CHECK_FALSE(inv.carriesBag());
    for (const auto id : {Id::Rocket, Id::Flame, Id::Rotary}) {
        inv.receive(id);
        inv.receive(id);
        CHECK(inv.ammo(id) == 3000);
        CHECK(inv.carriesBag());
    }
    REQUIRE(inv.select(1));
    CHECK(inv.carriesBag());
    for (auto visual : {weapons::Visual::MilitaryBag, weapons::Visual::Missile, weapons::Visual::Tracer}) {
        const auto model = gen::weaponParts(Id::Count, visual);
        mesh_checks::checkValid(model.body, .3f);
    }
}

TEST_CASE("military aprons have a clear attack pad and both helicopter variants take damage") {
    const auto& plan = plan42();
    CHECK_FALSE(gen::armed(gen::Craft::Heli));
    CHECK_FALSE(gen::armed(gen::Craft::Jet));
    CHECK(gen::armed(gen::Craft::Fighter));
    const auto type = gen::Craft::AttackHeli;
    CHECK(gen::armed(type));
    mesh_checks::checkValid(gen::craftBody(type), .3f);
    CHECK_FALSE(gen::craftProp(type).empty());
    CHECK_FALSE(gen::craftGear(type).empty());
    int bases = 0;
    for (const auto& a : plan.airfields()) {
        if (!a.military) continue;
        ++bases;
        const auto pad = gen::attackStand(a);
        CHECK(a.paved(pad, -9.));
        CHECK(glm::distance(pad, gen::aircraftStand(a)) > 16.);
        CHECK(gen::hangarOf(a).front - a.local(pad).y > 8.);
        const glm::dvec3 at(pad.x, a.height + 1., pad.y);
        phys::World world;
        Planes planes(world, plan);
        planes.update(at, [](glm::dvec2) { return true; });
        REQUIRE(planes.enter(at));
        REQUIRE(planes.flown()->craft() == type);
        CHECK(planes.flown()->heli());
        JPH::BodyID id;
        glm::dvec3 hit;
        const auto end = at + glm::dvec3(0, -4, 0);
        REQUIRE(world.sweepRound(at + glm::dvec3(0, 15, 0), end, JPH::BodyID(), id, hit));
        CHECK(id == planes.flown()->id());
        CHECK_FALSE(world.sweepRound(at, end, planes.flown()->id(), id, hit));
        planes.hit(id, phys::Aircraft::kBlastJ - 1);
        CHECK_FALSE(planes.flown()->crashed());
        planes.hit(id, 1);
        CHECK(planes.takeCrash().has_value());
        CHECK_FALSE(planes.takeCrash().has_value());
        CHECK(planes.flying());
    }
    CHECK(bases > 0);
    phys::World world;
    phys::Aircraft news(world, gen::Craft::Heli, plan.island(), {0, 1000, 0}, 0.f);
    news.hit(phys::Aircraft::kBlastJ);
    CHECK(news.crashed());
}

TEST_CASE("aircrew can fire both weapons without spending infantry ammunition" * doctest::test_suite("full")) {
    const auto& plan = plan42();
    const auto field = std::find_if(plan.airfields().begin(), plan.airfields().end(), [](const auto& a) { return a.military; });
    REQUIRE(field != plan.airfields().end());
    const People people(plan.seed());
    for (bool rotor : {false,true}) {
        CAPTURE(rotor);
        Play play(plan, &people);
        Camera camera;
        const auto stand = rotor ? gen::attackStand(*field) : gen::aircraftStand(*field);
        const auto craft = rotor ? gen::Craft::AttackHeli : gen::Craft::Fighter;
        const auto door = gen::craftSpec(craft).door;
        const glm::dvec2 right(-field->side.y, field->side.x);
        play.spawn(stand + right * double(door.x) - field->side * double(door.z), 0.f);
        const auto advance = [&] { play.update({}, {}, 1.f / 60.f, camera); };
        for (int i = 0; i < 5000 && !play.settled(); ++i) {
            advance();
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        REQUIRE(play.settled());
        CHECK_FALSE(play.fireAircraft(weapons::AirWeapon::Missile));
        REQUIRE(play.toggleCar());
        REQUIRE(play.armedAircraft());
        CHECK(play.plane()->craft() == craft);
        // Fire while airborne. A bomb released on the apron hits the
        // launching fighter before the next release can be tested.
        play.teleport(field->gate(),camera);
        for (int i=0;i<6000 && !play.controllable();++i) {
            advance();
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        REQUIRE(play.controllable());
        REQUIRE(play.plane()->altitude()>30.f);
        REQUIRE(play.shoot(camera));
        REQUIRE(play.fireAircraft(weapons::AirWeapon::Missile));
        CHECK_FALSE(play.fireAircraft(weapons::AirWeapon::Missile));
        CHECK_FALSE(play.fireAircraft(weapons::AirWeapon::Cannon));
        advance();
        CHECK(play.activeAirRounds() == 2);
        std::vector<weapons::Draw> draws;
        play.weaponDraws(camera, draws, true);
        for (const auto model : {weapons::Visual::Tracer, weapons::Visual::Missile})
            CHECK(std::count_if(draws.begin(), draws.end(), [&](const auto& d) { return d.visual == model; }) == 1);
        for (int i=1;i<20;++i) advance();
        CHECK_FALSE(play.fireAircraft(weapons::AirWeapon::Missile));
        advance();
        CHECK(play.fireAircraft(weapons::AirWeapon::Missile));
        CHECK(play.fireAircraft(weapons::AirWeapon::Cannon));
        CHECK(play.shotsFired() == 4);
        CHECK_FALSE(play.firePayload());
        for (int i=0;i<21;++i) advance();
        CHECK_FALSE(play.fireAircraft(rotor ? weapons::AirWeapon::Bomb : weapons::AirWeapon::Incendiary));
        REQUIRE(play.firePayload());
        CHECK(play.bombReleased(play.shotsFired())==!rotor);
        CHECK_FALSE(play.firePayload());
        const int ticks=rotor ? 21 : 39;
        for (int i=0;i<ticks-1;++i) advance();
        CHECK_FALSE(play.firePayload());
        advance();
        REQUIRE(play.firePayload());
        draws.clear();
        play.weaponDraws(camera,draws,true);
        const auto model=rotor ? weapons::Visual::Incendiary : weapons::Visual::Bomb;
        CHECK(std::any_of(draws.begin(),draws.end(),[&](auto& d){return d.visual==model;}));
        CHECK(play.inventory().ammo(weapons::Id::Pistol) == 600);
        CHECK_FALSE(play.inventory().owns(weapons::Id::Rocket));
        CHECK_FALSE(play.plane()->crashed());
    }
}

TEST_CASE("home airfields have regional and battlefield bases, civilian strips and jets at both new hubs") {
    const auto& plan = plan42();
    int bases = 0, civilian = 0, jets = 0;
    for (const auto& a : plan.airfields()) {
        if (a.military) {
            ++bases;
            for (const auto at : gen::barracksOf(a)) {
                const auto world = a.at(at.x, at.y);
                CHECK(a.paved(world));
                CHECK(a.apronTo() - at.y < 15.0);
                CHECK(std::abs(at.x) + 10.0 < town::kApronHalf);
                const auto cell = grid::cellAt(world.x, world.y);
                const auto data=gen::cellColliders(plan,cell);
                const auto local = world - grid::cellOrigin(cell);
                const auto b=std::find_if(data.buildings.begin(),data.buildings.end(),[&](const auto& building) {
                    return building.facility==gen::Facility::Barracks &&
                           glm::distance(glm::dvec2(building.centre),local)<.02;
                });
                REQUIRE(b!=data.buildings.end());
                const auto& box=data.boxes.at(std::size_t(b-data.buildings.begin()));
                CHECK(glm::distance(glm::dvec2(box.centre.x,box.centre.z),local)<.02);
                CHECK(std::count_if(data.boxes.begin(),data.boxes.end(),[&](const auto& other) {
                    return glm::distance(glm::dvec2(other.centre.x,other.centre.z),local)<.02;
                })==1);
            }
        } else ++civilian;
        if (town::largeAirport(a)) {
            phys::World world;
            Planes planes(world,plan);
            planes.update({a.centre.x,a.height,a.centre.y},[](auto){return true;});
            std::vector<AircraftDraw> draws;
            planes.draws(1.f,draws);
            const int jetsHere=a.length>=3600. ? 5 : 4;
            CHECK(std::count_if(draws.begin(),draws.end(),[](const auto& d) {
                return d.craft==gen::Craft::Jet;
            })==jetsHere);
            for (int i=0;i<jetsHere;++i) {
                const auto p=gen::aircraftStand(a,i);
                CHECK(a.paved(p,-8.));
                for (int j=0;j<i;++j) CHECK(glm::distance(p,gen::aircraftStand(a,j))>20.);
            }
        } else CHECK(gen::aircraftCount(a)==1);
        if (a.businessJet) {
            ++jets;
            CHECK_FALSE(a.military);
        }
    }
    MESSAGE(bases << " military airfields and " << civilian << " civilian");
    const auto home=std::count_if(plan.airfields().begin(),plan.airfields().end(),
                                  [](const auto& a){return a.military && a.town>=0;});
    CHECK(home == town::kMilitaryBases);
    CHECK(bases >= home+12);
    CHECK(civilian >= town::kExtraCivilianStrips + 1);
    CHECK(jets == 3);
}

TEST_CASE("air payloads use unpowered falls and powered incendiary flight") {
    const glm::dvec3 at(10,1100,42),forward(0,0,1),velocity(90,0,0);
    auto bomb=weapons::AirRound::launch(at,forward,velocity,weapons::AirWeapon::Bomb);
    auto missile=weapons::AirRound::launch(at,forward,velocity,weapons::AirWeapon::Incendiary);
    CHECK(bomb.velocity==velocity);
    CHECK_FALSE(bomb.powered());
    CHECK(missile.powered());
    for (int i=0;i<900;++i) {
        bomb.advance(1./90.);
        missile.advance(1./90.);
    }
    CHECK(bomb.alive());
    CHECK(bomb.position.y<650.);
    CHECK(bomb.position.x>800.);
    CHECK(bomb.position.z==at.z);
    CHECK(missile.position.z>bomb.position.z+1000.);
    for (auto v:{weapons::Visual::Bomb,weapons::Visual::Incendiary})
        CHECK_FALSE(gen::weaponParts(weapons::Id::Count,v).body.empty());
}

TEST_CASE("free flight sees the fighter and attack helicopter before and after the apron loads") {
    const auto& plan=plan42();
    phys::World world;
    Planes planes(world,plan);
    const auto air=std::find_if(plan.airfields().begin(),plan.airfields().end(),[](const auto& a){return a.military;});
    REQUIRE(air!=plan.airfields().end());
    const auto stand=gen::attackStand(*air);
    const glm::dvec3 eye(stand.x,air->height+60.,stand.y);
    for (bool loaded:{false,true}) {
        if (loaded) planes.update(eye,[](glm::dvec2){return true;});
        std::vector<AircraftDraw> draws;
        planes.spectator(1.f,eye,draws);
        const auto count=[&](gen::Craft craft,glm::dvec2 point) {
            return std::count_if(draws.begin(),draws.end(),[&](const auto& d) {
                return !d.cockpit && d.craft==craft && glm::distance(point,glm::dvec2(d.origin.x,d.origin.z))<1.;
            });
        };
        CHECK(count(gen::Craft::AttackHeli,stand)==1);
        CHECK(count(gen::Craft::Fighter,gen::aircraftStand(*air,0))==1);
        if (!loaded) {
            draws.clear();
            planes.draws(1.f,draws);
            CHECK(draws.empty());
        }
    }
}

TEST_CASE("military canopies use exterior glass in free flight and clear glass in the cockpit") {
    for (auto type:{gen::Craft::AttackHeli,gen::Craft::Fighter}) for (bool cockpit:{true,false}) {
        int glass=0;
        for (const auto& vertex:gen::craftBody(type,cockpit)) {
            if (vertex.material!=std::uint32_t(Material::CarGlass)) continue;
            CHECK(vertex.windowId==(cockpit ? 1u : 0u));
            ++glass;
        }
        CHECK(glass>0);
    }
}

TEST_CASE("cold air rounds hit the correct tower storey before and between Jolt loads") {
    const auto& plan=plan42();
    weapons::AirBuildings blocks(plan);
    weapons::AirBuildings::Owners owners;
    fire::Scene fires;
    // The front of this two-tier 35-storey tower reaches across a cell
    // boundary. The neighbour has finished loading before the actual owner.
    constexpr grid::CellCoord cell{0,-2};
    std::optional<gen::InteriorPlan> tower;
    for (const auto& building:gen::planCell(plan,cell)) {
        if (building.type!=gen::BuildingType::HighRise) continue;
        const auto rooms=gen::interiorPlan(building,grid::cellOrigin(cell));
        if (rooms && rooms->floors.size()==35) {
            tower=rooms;
            break;
        }
    }
    REQUIRE(tower);
    const auto& floor=tower->floors[24];
    const auto wall=tower->world({floor.bounds.centre().x,(floor.base+floor.top)*.5f,floor.bounds.max.y});
    const glm::dvec3 front(tower->front.x,0,tower->front.y);
    const auto neighbour=grid::cellAt(wall.x,wall.z);
    REQUIRE_FALSE(neighbour==cell);
    owners[grid::key(neighbour)].loaded=true;
    auto round=weapons::AirRound::launch({},-front,{},weapons::AirWeapon::Cannon);
    for (int i=0;i<70;++i) round.advance(1./90.);
    const auto before=round.position;
    round.advance(1./90.);
    const auto step=round.position-before;
    const auto start=wall-step*.25, end=start+step;
    // Stopping the sweep at an earlier solid hit must shield the wall.
    CHECK_FALSE(blocks.trace(start,wall+front*.1,owners,fires));
    const auto hit=blocks.trace(start,end,owners,fires);
    REQUIRE(hit);
    CHECK(hit->cell==cell);
    CHECK(hit->building.seed==tower->seed);
    CHECK(glm::distance(hit->point,wall)<.001);

    auto& owner=owners[grid::key(cell)];
    owner.cell=cell;
    CHECK(blocks.trace(start,end,owners,fires)); // worker pending
    owner.loaded=true;
    CHECK_FALSE(blocks.trace(start,end,owners,fires));
    owners.erase(grid::key(cell));
    CHECK(blocks.trace(start,end,owners,fires));

    CHECK(glm::length(round.position)>500.);
    CHECK(round.joules()<7000);
    REQUIRE(round.breaksCladding());
    CHECK(weapons::breachCladding(fires,cell,hit->building,hit->point));
    const auto* damage=fires.state(cell,tower->seed);
    REQUIRE(damage);
    REQUIRE(damage->breaches.size()==1);
    CHECK(damage->breaches.front().bottom==floor.base);
    CHECK(damage->breaches.front().top==floor.top);
    CHECK(damage->breaches.front().radius==doctest::Approx(1.8f));
    for (int i=0;i<100;++i) round.advance(1./90.);
    CHECK_FALSE(round.breaksCladding());
}

TEST_CASE("remote military airfields and roadside barracks span the backcountry") {
    const auto& plan=plan42();
    town::RoadComponents network(plan.roads());
    int nearby=0, distant=0, remotePosts=0;
    for (const auto& a:plan.airfields()) {
        if (!a.military || a.town>=0) continue;
        CHECK(a.length==town::kBaseLength);
        CHECK(a.width==town::kBaseWidth);
        CHECK(plan.metro().district(a.centre)==town::District::Rural);
        CHECK(glm::length(a.centre)>80000.);
        const auto root=network.rootAt(a.gate());
        REQUIRE(root);
        CHECK(std::any_of(plan.airfields().begin(),plan.airfields().end(),[&](const auto& field){
            return !field.military && network.rootAt(field.gate())==root;
        }));
        for (const auto& hood:plan.hoods())
            REQUIRE(glm::distance(hood.centre,a.centre)>hood.reach+3000.);
        for (const auto& b:plan.airfields()) if (b.military && &a!=&b)
            REQUIRE(glm::distance(a.centre,b.centre)>=65000.);
        if (glm::length(a.centre)>500000.) ++distant;
        else ++nearby;
    }
    const auto& posts=plan.outposts();
    REQUIRE(posts.size()%2==0);
    for (std::size_t i=0;i<posts.size();i+=2) {
        const auto p=posts[i].centre;
        CHECK(glm::distance(p,posts[i+1].centre)==doctest::Approx(24.));
        const auto centre=(p+posts[i+1].centre)*.5;
        if (const auto tile=plan.layout(town::layoutAt(centre)))
            for (const auto& plot:tile->plots)
                REQUIRE(glm::distance(centre,plot.centre)+1e-6>=110.+glm::length(plot.size)*.5);
        if (glm::length(p)>100000.) ++remotePosts;
        for (std::size_t j=0;j<i;j+=2) CHECK(glm::distance(p,posts[j].centre)>9900.);
    }
    MESSAGE(nearby," regional, ",distant," distant military runways, ",posts.size()/2,
            " roadside barracks pairs, ",remotePosts," beyond 100 km");
    CHECK(nearby>=6);
    CHECK(distant>=6);
    CHECK(posts.size()>=48);
    CHECK(remotePosts>=10);
}
