#include "boats.hpp"
#include "road_components.hpp"
#include "gen/boat.hpp"
#include "gen/cell.hpp"
#include "gen/harbour.hpp"
#include "gen/front_walk.hpp"
#include "mesh.hpp"
#include "shared_plan.hpp"
#include "province_survey.hpp"
#include "sea.hpp"
#include "shipping.hpp"

#include <doctest.h>

#include "port_court.hpp"
#include "province_islets.hpp"

TEST_CASE("Iberian ports keep their courts inland with walkable arched halls" * doctest::test_suite("full")) {
    const town::Plan plan(town::province::window(town::planet(42).front(),{3,3}));
    int villages=0;
    for (const auto& h:plan.harbours()) {
        if (!h.iberian()) continue;
        ++villages;
        CHECK(h.yardDepth>215.);
        checkPortCourt(plan,h);
    }
    CHECK(villages>0);
    checkOffshoreClusters(plan);
}

TEST_CASE("harbours put road gates inland and berth the boats in navigable water") {
    const auto& plan = plan42();
    REQUIRE(std::count_if(plan.harbours().begin(), plan.harbours().end(), [](const auto& h){return !h.cargo();}) == 5);
    for (const auto& harbour : plan.harbours()) {
        CAPTURE(harbour.terminal());
        CHECK(harbour.roadAccess);
        CHECK(plan.island().shore(harbour.gate()) > 25.0);
        CHECK(plan.island().ground(harbour.gate()) == doctest::Approx(harbour.deck - 0.12));
        bool roadAtGate = false;
        for (const auto& road : plan.roads().roads)
            for (const auto& point : road.pts) roadAtGate |= glm::distance(point, harbour.gate()) < 2.0;
        CHECK(roadAtGate);
        const auto water = harbour.at(0.0, harbour.terminal() ? 68.0 : 61.0);
        CHECK(plan.island().ground(water) < (harbour.terminal() ? -8.0 : -2.0));
        CHECK(glm::length(harbour.sea) == doctest::Approx(1.0));

        const auto centre = grid::cellAt(harbour.shore.x, harbour.shore.y);
        std::size_t supports = 0, vertices = 0, ramps = 0;
        for (int z = -1; z <= 1; ++z)
            for (int x = -1; x <= 1; ++x) {
                const grid::CellCoord cell{centre.x + x, centre.z + z};
                gen::CellColliders shapes;
                shapes.cell = cell;
                gen::harbourColliders(shapes, plan);
                supports += shapes.boxes.size();
                ramps += shapes.triangles.size();
                std::vector<Vertex> mesh;
                gen::addHarbours(mesh, plan, cell, 2);
                vertices += mesh.size();
            }
        CHECK(supports > 40);
        CHECK(vertices > 3000);
        if (!harbour.terminal()) CHECK(ramps == 4 * 6);
    }
}

TEST_CASE("boat models sit across their waterline and give the bow room") {
    for (const auto kind : {gen::BoatKind::Freighter, gen::BoatKind::Motor, gen::BoatKind::Sail}) {
        const auto size = gen::boatSize(kind);
        std::vector<Vertex> vertices;
        MeshBuilder m(vertices);
        gen::addBoat(m, kind, 42, 0);
        REQUIRE(!vertices.empty());
        const auto [low, high] = std::minmax_element(vertices.begin(), vertices.end(), [](const Vertex& a, const Vertex& b) {
            return a.pos.y < b.pos.y;
        });
        CHECK(low->pos.y == doctest::Approx(-size.draft));
        CHECK(high->pos.y > size.deck);
        for (const auto& x : vertices)
            REQUIRE(glm::dot(x.normal, x.normal) == doctest::Approx(1.0f).epsilon(0.001f));
    }
}

TEST_CASE("the coastal routes stay at sea and the vessels follow the same fixed swell") {
    const auto& plan = plan42();
    const sea::Shipping shipping(plan);
    const auto marinas=std::count_if(plan.harbours().begin(),plan.harbours().end(),[](const auto& port){return !port.terminal();});
    REQUIRE(marinas==2);
    REQUIRE(shipping.routes().size() == plan.harbours().size()+marinas);
    for (const auto& route : shipping.routes()) {
        REQUIRE(route.arc.size() == route.path.size());
        REQUIRE(route.arc.back() > 200.0);
        CHECK(glm::distance(route.at(0.0), route.at(route.arc.back())) < 1e-8);
        const auto size = gen::boatSize(route.kind);
        bool changingWaterline = false;
        for (float t = 0.0f; t <= float(route.arc.back() / route.speed); t += 2.0f) {
            const auto pose = route.pose(t);
            const glm::dvec2 p(pose.origin.x, pose.origin.z);
            CHECK(plan.island().ground(p) + size.draft < 0.0);
            CHECK(pose.origin.y == doctest::Approx(sea::height(p, t)));
            const glm::vec3 up(pose.rotation[1]), forward(pose.rotation[2]);
            CHECK(glm::length(up) == doctest::Approx(1.0f));
            CHECK(glm::dot(up, forward) == doctest::Approx(0.0f).epsilon(0.00001f));
            changingWaterline = changingWaterline || std::abs(pose.origin.y - route.pose(0.0f).origin.y) > 0.1;
        }
        CHECK(changingWaterline);
    }
}

TEST_CASE("a moving motorboat can be taken once the player matches its course") {
    sea::Shipping shipping(plan42());
    const auto& routes = shipping.routes();
    const auto motor = std::find_if(routes.begin(), routes.end(), [](const auto& route) {
        return route.kind == gen::BoatKind::Motor;
    });
    REQUIRE(motor != routes.end());
    const auto pose = motor->pose(8.0f);
    const auto velocity = glm::vec3(pose.rotation[2]) * float(motor->speed);
    CHECK_FALSE(shipping.takeMotor(pose.origin + glm::dvec3(20, 0, 0), velocity, 8.0f));
    CHECK_FALSE(shipping.takeMotor(pose.origin, -velocity, 8.0f));
    const auto transfer = shipping.takeMotor(pose.origin + glm::dvec3(3, 0, 0), velocity, 8.0f);
    REQUIRE(transfer);
    CHECK(transfer->pose.origin == pose.origin);
    CHECK(transfer->velocity == velocity);
    CHECK_FALSE(shipping.takeMotor(pose.origin, velocity, 8.0f));
}

TEST_CASE("the outer pontoon supports boarding and returning to the dock") {
    const auto& plan = plan42();
    const auto& ports = plan.harbours();
    const auto dock = std::find_if(ports.begin(), ports.end(), [](const auto& h) { return !h.terminal(); });
    REQUIRE(dock != ports.end());
    const auto& marina = *dock;
    const auto p = marina.at(-19.0, 80.0);
    const auto cell = grid::cellAt(p.x, p.y);
    phys::World world;
    for (int z = -1; z <= 1; ++z)
        for (int x = -1; x <= 1; ++x) {
            gen::CellColliders shapes;
            shapes.cell = {cell.x + x, cell.z + z};
            gen::harbourColliders(shapes, plan);
            world.addStatic(shapes);
        }
    world.step();
    sea::Boats boats(world, plan);
    REQUIRE(boats.enter({float(p.x), 0.88f, float(p.y)}, 0.0f));
    REQUIRE(boats.driven()->kind() == gen::BoatKind::Motor);
    const auto feet = boats.leave();
    REQUIRE(feet);
    CHECK(feet->y == doctest::Approx(0.89f).epsilon(0.02f));
    CHECK(boats.driven() == nullptr);
    boats.stream(p + glm::dvec2(1000, 0), 0.0f);
    CHECK(boats.enter(*feet, 0.0f));
}

TEST_CASE("both continents have a city connected to a deep water port and a long civilian runway") {
    const auto& plan=plan42();
    town::RoadComponents roads(plan.roads());
    int east=0, west=0;
    for (const auto& a : plan.airfields()) {
        if (a.military || a.town>=0 || a.widebodyAirport() || a.length < 3000.) continue;
        auto root=roads.rootAt(a.gate());
        REQUIRE(root);
        CHECK(a.width >= 45.);
        CHECK(std::any_of(plan.harbours().begin(), plan.harbours().end(), [&](const auto& h) {
            return h.terminal() && roads.rootAt(h.gate())==root;
        }));
        const auto& cities=plan.metro().metros();
        CHECK(std::any_of(cities.begin(),cities.end(),[&](const auto& city) {
            return city.population>=600000 && roads.rootAt(city.centre)==root;
        }));
        (glm::dot(a.centre,-plan.island().beachDir())>0. ? east : west)++;
    }
    CHECK(east==1);
    CHECK(west==1);
}

TEST_CASE("archipelago streets and buildings stand on dry islands connected by driveable bridges") {
    const auto& plan=plan42();
    const auto& land=plan.island();
    const auto& net=plan.roads();
    const auto& hoods=plan.hoods();
    const auto first=std::find_if(hoods.begin(),hoods.end(),[](auto& h) { return h.archipelago; });
    REQUIRE(first!=hoods.end());
    const int id=first->town;
    const auto& city=plan.towns().at(id);
    REQUIRE(city.city);
    REQUIRE(city.hoods>=3);
    int lots=0, buildings=0, waterfront=0, bridges=0;
    for (int i=0; i<city.hoods; ++i) {
        const auto& hood=hoods.at(city.firstHood+i);
        CHECK(hood.archipelago);
        CHECK(land.ground(hood.centre)>2.);
        const auto lo=grid::cellAt(hood.centre.x-162.,hood.centre.y-162.);
        const auto hi=grid::cellAt(hood.centre.x+162.,hood.centre.y+162.);
        int count=0;
        for (int z=lo.z; z<=hi.z; ++z) for (int x=lo.x; x<=hi.x; ++x) {
            const grid::CellCoord cell{x,z};
            for (const auto& building : gen::planCell(plan,cell)) {
                const auto p=grid::cellOrigin(cell)+glm::dvec2(building.centre);
                if (glm::distance(p,hood.centre)>162.) continue;
                CHECK(land.ground(p)>1.);
                if (land.shore(p)<80.) ++waterfront;
                ++count;
            }
        }
        CAPTURE(i);
        CHECK(count>=10);
        buildings+=count;
    }
    for (const auto& p : plan.plots()) if (hoods.at(p.hood).archipelago) {
        for (int i=0; i<4; ++i) CHECK(land.ground(p.corner(i))>1.);
        ++lots;
    }
    for (std::size_t i=0; i<net.roads.size(); ++i)
        if (net.roads[i].town==id) CHECK(plan.roadHasAccess(i));
    for (const auto& span : net.viaducts) {
        const auto& r=net.roads[span.road];
        const int to=plan.region(r.pts.back()).hood;
        if (to<0 || hoods.at(to).town!=id) continue;
        CHECK(plan.roadHasAccess(span.road));
        ++bridges;
        REQUIRE(r.grade);
        const auto a=r.pts.front(), b=r.pts.back(), mid=(a+b)*.5;
        CHECK(land.ground(a)>0.);
        CHECK(land.ground(b)>0.);
        CHECK(land.shore(mid)<-12.);
        CHECK(land.ground(mid)<-1.);
        CHECK(town::surfaceHeight(land,net,int(span.road),mid)>7.);
        const double length=glm::distance(a,b);
        for (double s=4.; s<length; s+=4.) CHECK(std::abs(r.gradeAt(s)-r.gradeAt(s-4.))<.5);
    }
    MESSAGE("Archipelago at " << city.centre.x << ", " << city.centre.y << " with " << lots << " lots, "
            << buildings << " buildings (" << waterfront << " by water), " << bridges << " bridges");
    const auto& marina=plan.harbours().back();
    REQUIRE_FALSE(marina.terminal());
    town::RoadComponents network(net);
    const auto gate=network.rootAt(marina.gate());
    REQUIRE(gate);
    CHECK(network.rootAt(city.centre)==gate);
    for (const float pier : town::kMarinaPiers)
        for (double z=32.; z<130.; z+=2.) CHECK(land.ground(marina.at(pier,z))<-1.);
    phys::World world;
    sea::Boats boats(world,plan);
    const auto dock=marina.at(-19.,80.);
    REQUIRE(boats.enter({float(dock.x),.88f,float(dock.y)},0.f));
    CHECK(boats.driven()->kind()==gen::BoatKind::Motor);
    CHECK(waterfront>=15);
    CHECK(bridges>=3);
}

TEST_CASE("archipelago outer chains have distinct dry islands, cottages, solid piers and boardable boats") {
    const auto& plan=plan42();
    const auto& land=plan.island();
    const auto& group=land.islets();
    int chains=0, outer=0, cottages=0, concrete=0, houses=0;
    double channel=1e9;
    for (const auto& a : group.all()) {
        if (!a.chain) continue;
        chains=std::max(chains,a.chain);
        CHECK(land.shore(a.centre)>0.);
        CHECK(land.ground(a.centre)>0.);
        for (const auto& b : group.all()) {
            if (&a==&b) continue;
            channel=std::min(channel,glm::distance(a.centre,b.centre)-a.radius()-b.radius());
        }
    }
    MESSAGE("islands="<<group.all().size()<<", chains="<<chains<<", piers="<<group.docks().size());
    REQUIRE(group.all().size()>=480);
    REQUIRE(chains>=10);
    CHECK(channel>64.);
    REQUIRE(group.docks().size()>=30);
    phys::World world;
    sea::Boats boats(world,plan);
    int motor=0, fishing=0, rowing=0;
    for (const auto& dock : group.docks()) {
        CAPTURE(dock.seed);
        concrete+=dock.concrete();
        houses+=dock.boathouse();
        if (glm::distance(dock.house,plan.harbours().back().shore)>6000.) ++outer;
        const auto cell=grid::cellAt(dock.house.x,dock.house.y);
        const auto buildings=gen::planCell(plan,cell);
        const bool house=std::any_of(buildings.begin(),buildings.end(),[&](const auto& b) {
            return b.cottage && b.seed==dock.seed && b.footing>0.f && glm::distance(grid::cellOrigin(cell)+
                glm::dvec2(b.centre+b.forward*b.walk.gate.y),dock.pier)<.5;
        });
        CHECK(house);
        cottages+=house;
        // Lots on roadless islands must survive the empty-plot early out.
        // Look for both ends of the path, including cross-cell walks.
        for (const auto end : {dock.pier,dock.house+dock.out*8.}) {
            const auto part=grid::cellAt(end.x,end.y);
            std::vector<Vertex> ground,walk;
            gen::TerrainSurface terrain(ground,gen::terrainQuads(1),grid::kCellSize);
            gen::addTerrain(ground,land,part,1,nullptr,&terrain);
            gen::addFrontWalks(walk,plan,part,1,terrain);
            CHECK(std::any_of(walk.begin(),walk.end(),[&](const Vertex& v) {
                return glm::distance(grid::cellOrigin(part)+glm::dvec2(v.pos.x,v.pos.z),end)<3.;
            }));
        }
        const auto mid=dock.pier+dock.out*(.5*dock.length);
        const auto owner=grid::cellAt(mid.x,mid.y);
        gen::CellColliders physics{};
        physics.cell=owner;
        gen::harbourColliders(physics,plan);
        CHECK(std::any_of(physics.boxes.begin(),physics.boxes.end(),[&](const auto& box) {
            return std::abs(box.half.z*2.-dock.length)<.001 &&
                std::abs(box.centre.y+box.half.y-dock.deck)<.001;
        }));
        std::vector<Vertex> deck;
        gen::addHarbours(deck,plan,owner,1);
        CHECK(!deck.empty());
        const auto surface=dock.concrete() ? Material::Concrete : Material::FloorBoards;
        CHECK(std::any_of(deck.begin(),deck.end(),[&](const auto& v) {
            return v.material==std::uint32_t(surface) && std::abs(v.pos.y-dock.deck)<.001;
        }));
        const auto at=dock.pier+dock.out*(dock.length-2.6);
        REQUIRE(boats.enter({at.x,dock.deck,at.y},0.f));
        const auto kind=boats.driven()->kind();
        motor+=kind==gen::BoatKind::Motor;
        fishing+=kind==gen::BoatKind::Fishing;
        rowing+=kind==gen::BoatKind::Rowboat;
        const auto hull=gen::boatSize(kind);
        if (dock.boathouse()) {
            int roof=0;
            const auto side=glm::dvec2(dock.out.y,-dock.out.x);
            for (int j=-1;j<=1;++j) for (int i=-1;i<=1;++i) {
                gen::CellColliders scene{};
                scene.cell={owner.x+i,owner.z+j};
                gen::harbourColliders(scene,plan);
                const auto base=grid::cellOrigin(scene.cell);
                for (const auto& box : scene.boxes) {
                    const auto pos=base+glm::dvec2(box.centre.x,box.centre.z)-dock.pier;
                    const double x=glm::dot(pos,side),z=glm::dot(pos,dock.out);
                    if (z+box.half.z<0. || z-box.half.z>dock.length+4. || std::abs(x)>8.) continue;
                    if (box.centre.y+box.half.y>dock.deck+.005 && box.centre.y-box.half.y<dock.deck+2.)
                        CHECK(std::abs(x)-box.half.x>.49);
                    if (z+box.half.z>dock.length-2.6-hull.length*.5 && box.centre.y-box.half.y<4.2)
                        CHECK(std::abs(x-2.65)-box.half.x>hull.beam*.5);
                }
                for (const auto& v : scene.triangles) {
                    if (glm::distance(base+glm::dvec2(v.x,v.z),mid)>13.) continue;
                    CHECK(v.y>4.2f);
                    ++roof;
                }
            }
            CHECK(roof>0);
        }
        for (double d=-.5*hull.length;d<32.;d+=1.)
            CHECK(land.ground(dock.berth()+dock.out*d)<-hull.draft-.35);
        REQUIRE(boats.leave());
    }
    MESSAGE("cottages="<<cottages<<", remote="<<outer<<", motor="<<motor<<", fishing="<<fishing<<", row="<<rowing);
    MESSAGE("concrete piers="<<concrete<<", covered berths="<<houses);
    CHECK(concrete>=3);
    CHECK(houses>=3);
    CHECK(concrete<cottages/2);
    CHECK(houses<cottages/2);
    CHECK(outer>=20);
    CHECK(motor>0);
    CHECK(fishing>0);
    CHECK(rowing>0);
}

TEST_CASE("archipelago windward cliffs rise steeply above the water and preserve sheltered beaches") {
    const auto& land=plan42().island();
    int rugged=0, high=0, steep=0, beaches=0;
    for (const auto& island : land.islets().all()) {
        if (!island.cliffs()) continue;
        ++rugged;
        if (island.half.y<41.) continue;
        ++high;
        const auto rise=[&](glm::dvec2 dir) {
            double lo=0., hi=island.radius()+1.;
            for (int i=0;i<20;++i) {
                const double t=(lo+hi)*.5;
                (island.shore(island.centre+dir*t)>0. ? lo : hi)=t;
            }
            const auto water=island.centre+dir*(lo+1.);
            CHECK(land.groundBeforeRoadCuts(water)<0.);
            return land.groundBeforeRoadCuts(water-dir*9.);
        };
        steep+=rise(island.windward())>9.;
        beaches+=rise(-island.windward())<4.;
    }
    MESSAGE(rugged, " cliff islands, ", steep, " steep headlands, ", beaches, " lee beaches");
    REQUIRE(rugged>35);
    CHECK(rugged<int(land.islets().all().size()/2));
    REQUIRE(high>12);
    CHECK(steep>high/2);
    CHECK(beaches>high/2);
}
