#include "gen/parking_lots.hpp"
#include "gen/driveways.hpp"
#include "gen/front_walk.hpp"
#include "gen/parking.hpp"
#include "gen/yard.hpp"
#include "gen/forecourt.hpp"
#include "gen/news.hpp"
#include "planes.hpp"
#include "parking_sites.hpp"
#include "physics.hpp"
#include "feature_plan.hpp"
#include "vehicle.hpp"

#include <doctest.h>
#include <set>

TEST_CASE("surface parking reserves real plots and supplies floors, entrances and usable spaces") {
    const auto& plan = featurePlan42();
    int surface = 0, station = 0, checked = 0, cars = 0;
    for (const auto& plot : plan.plots()) {
        surface += plot.parking == town::ParkingUse::Surface;
        station += plot.parking == town::ParkingUse::Station;
        if (plot.parking == town::ParkingUse::None || plot.parking == town::ParkingUse::Garage || checked >= 8) continue;
        ++checked;
        const auto cell = grid::cellAt(plot.centre.x, plot.centre.y);
        gen::CellColliders physics{};
        physics.cell = cell;
        gen::parkingColliders(physics, plan);
        CHECK(physics.triangles.size() >= 6);
        REQUIRE(!physics.boxes.empty());
        const auto o = grid::cellOrigin(cell);
        const auto [low, high] = town::parkingHeights(plan.island(), plot);
        CHECK(high - low <= 1.15);
        bool hasSlab = false;
        for (const auto& box : physics.boxes)
            hasSlab |= glm::distance(o + glm::dvec2(box.centre.x, box.centre.z), plot.centre) < 0.03 &&
                       std::abs(box.centre.y + box.half.y - high - 0.055) < 0.01;
        CHECK(hasSlab);
        std::vector<gen::Plant> parked;
        gen::lotCars(parked, plan, cell);
        cars += int(parked.size());
        for (const auto& car : parked) {
            const auto p = o + glm::dvec2(car.pos.x, car.pos.z) - plot.centre;
            if (std::abs(glm::dot(p, plot.right())) > plot.size.x * 0.5 ||
                std::abs(glm::dot(p, plot.front)) > plot.size.y * 0.5) continue;
            CHECK(car.pos.y == doctest::Approx(high + 0.055).epsilon(0.001));
        }
    }
    CHECK(surface > 8);
    CHECK(station >= 1);
    CHECK(cars > 8);
}

TEST_CASE("the garage connects four driveable decks with ramps and parks cars on each") {
    const auto& plan = featurePlan42();
    const auto& plots = plan.plots();
    const auto site = std::find_if(plots.begin(), plots.end(), [](const auto& p) { return p.parking == town::ParkingUse::Garage; });
    REQUIRE(site != plots.end());
    const auto half = town::parkingHalf(*site);
    const auto [low, high] = town::parkingHeights(plan.island(), *site);
    const float ground = float(high + 0.055);
    const auto cell = grid::cellAt(site->centre.x, site->centre.y);
    phys::World world;
    gen::CellColliders physics{};
    physics.cell = cell;
    gen::parkingColliders(physics, plan);
    world.addStatic(physics);
    world.step();
    std::vector<gen::Plant> cars;
    gen::lotCars(cars, plan, cell);
    const auto origin = grid::cellOrigin(cell);
    for (int level = 0; level < town::kGarageDecks; ++level) {
        const float y = ground + level * town::kGarageRise;
        CHECK(world.groundBelow(float(site->centre.x), float(site->centre.y), y + 0.5f, y - 0.5f) == doctest::Approx(y));
        bool parked = false;
        for (const auto& car : cars) {
            const auto displacement = origin + glm::dvec2(car.pos.x, car.pos.z) - site->centre;
            if (std::abs(glm::dot(displacement, site->right())) < half.x &&
                std::abs(glm::dot(displacement, site->front)) < half.y && std::abs(car.pos.y - y) < 0.02f)
                parked = true;
        }
        CHECK(parked);
        if (level + 1 == town::kGarageDecks) continue;
        const double side = level % 2 == 0 ? 1.0 : -1.0;
        const auto mid = site->centre + site->right() * (side * (half.x - town::kGarageRamp * 0.5));
        const float ramp = y + town::kGarageRise * 0.5f;
        CHECK(world.groundBelow(float(mid.x), float(mid.y), ramp + 0.3f, ramp - 0.3f) == doctest::Approx(ramp).epsilon(0.001f));

        const auto forward = site->front * side;
        const auto start = mid - forward * (half.y - town::kGarageLanding + 2.45);
        phys::Vehicle car(world, gen::carSpec(gen::Model::Sedan),
                          {float(start.x), y + 0.21f, float(start.y)}, float(std::atan2(forward.x, forward.y)));
        const float target = y + town::kGarageRise - 0.15f;
        for (int tick = 0; tick < 720 && car.position().y < target; ++tick) {
            car.drive({.throttle = car.forwardSpeed() < 5.0f ? 0.65f : 0.0f}, phys::World::kStep);
            world.step();
            car.afterStep();
        }
        CHECK(car.position().y >= target);
        CHECK(car.body(1.0f)[1].y > 0.8f);
    }
}

TEST_CASE("parking footprint rejects crossing roads but permits a frontage access") {
    town::Plot plot; plot.centre = {0,0}; plot.front = {0,1}; plot.size = {30,40};
    plot.parking = town::ParkingUse::Surface;
    town::RoadNet roads;
    roads.roads.push_back({town::RoadKind::Street,8,2,-1,false,{{-50,0},{50,0}}});
    CHECK_FALSE(town::parkingClearOfRoads(plot, roads));
    roads.roads.back().pts = {{-50,24},{50,24}};
    CHECK(town::parkingClearOfRoads(plot, roads));
}
TEST_CASE("seed42 parking stays clear of the final road network") {
    const town::Plan& plan = plan42();
    int lots = 0;
    for (const auto& plot : plan.plots()) if (plot.parking != town::ParkingUse::None) {
        ++lots; CHECK(town::parkingClearOfRoads(plot, plan.roads()));
    }
    CHECK(lots > 0);
}

TEST_CASE("highway plot protection catches crossings even when every plot corner is clear") {
    town::Plot plot;
    plot.size = {60, 60};
    town::RoadNet net;
    net.roads.push_back({town::RoadKind::Highway, 12, 0, -1, false, {{-100, 0}, {100, 0}}});
    CHECK_FALSE(town::plotClearOfHighways(plot, net));
    plot.centre = {0, 60};
    CHECK(town::plotClearOfHighways(plot, net));
    plot.centre = {0, 0};
    plot.front = glm::normalize(glm::dvec2(1, 1));
    CHECK_FALSE(town::plotClearOfHighways(plot, net));
    net.roads.front().pts = {{0, 0}, {0, 10}};
    CHECK_FALSE(town::plotClearOfHighways(plot, net));
    net.roads.front().kind = town::RoadKind::Street;
    CHECK(town::plotClearOfHighways(plot, net));
}
TEST_CASE("a late street or turning bulb cannot cut through a yard or its hedge") {
    town::Plot plot;
    plot.size = {20, 32};
    plot.front = glm::normalize(glm::dvec2(1, 2));
    town::RoadNet net;
    auto& road = net.roads.emplace_back();
    road.kind = town::RoadKind::Street;
    road.width = 8;
    road.sidewalk = 2;
    for (double offset : {0., 22.65, 22.9}) {
        const auto p = plot.front * offset;
        road.pts = {p - plot.right()*50., p + plot.right()*50.};
        CHECK(town::plotClearOfRoads(plot, net) == (offset > 22.75));
    }
    road.pts = {plot.front * 60., plot.front * 24.};
    CHECK(town::plotClearOfRoads(plot, net));
    road.deadEnd = true;
    CHECK_FALSE(town::plotClearOfRoads(plot, net));
}
TEST_CASE("final road corridors contain no original village or city plots") {
    const auto& plan = plan42();
    for (const auto& plot : plan.plots()) {
        CAPTURE(plot.centre.x);
        CAPTURE(plot.centre.y);
        CAPTURE(plot.hood);
        CHECK(town::plotClearOfRoads(plot, plan.roads()));
    }
}

TEST_CASE("rotated building footprints exclude a road crossing the middle of the site") {
    const glm::dvec2 front = glm::normalize(glm::dvec2(1, 1)), side(front.y, -front.x);
    const glm::dvec2 centre(31.0, -23.0), half(9.0, 25.0);
    town::Road road{town::RoadKind::Collector, 9.0, 2.0, -1, false,
                    {centre - side * 50.0, centre + side * 50.0}};
    CHECK_FALSE(town::footprintClearOfRoad(centre, front, half, road));
    for (auto& p : road.pts) p += front * 29.0;
    CHECK_FALSE(town::footprintClearOfRoad(centre, front, half, road));
    for (auto& p : road.pts) p += front * 4.0;
    CHECK(town::footprintClearOfRoad(centre, front, half, road));
}

TEST_CASE("parking and rooftop news stations serve multiple neighbourhoods outside the centre") {
    const auto& plan = plan42();
    int lots=0, garages=0;
    for (const auto& plot : plan.plots()) {
        if (glm::distance(plot.centre,grid::kTownCentre)<2000.) continue;
        lots+=plot.parking==town::ParkingUse::Surface;
        garages+=plot.parking==town::ParkingUse::Garage;
    }
    MESSAGE("Outer lots " << lots << ", garages " << garages << ", regional studios " << plan.studios().size());
    CHECK(lots>20);
    CHECK(garages>=2);
    CHECK(plan.studios().size()>=3);
    phys::World world;
    Planes planes(world,plan);
    for (const auto& studio : plan.studios()) {
        CAPTURE(studio.plot);
        gen::CellColliders floor;
        floor.cell=grid::cellAt(studio.centre.x,studio.centre.y);
        floor.boxes = gen::buildingBoxes(gen::newsroom(plan,studio,floor.cell));
        REQUIRE(!floor.boxes.empty());
        world.addStatic(floor);
        CHECK(planes.lift(studio.door())==studio.exit());
        CHECK(planes.lift(studio.exit())==studio.door());
        const auto pad=studio.pad();
        const glm::dvec3 feet(pad.x,studio.roof(),pad.y);
        planes.update(feet,[](glm::dvec2) { return true; });
        REQUIRE(planes.enter(feet));
        REQUIRE(planes.flown()->heli());
        planes.abandon();
        CHECK(plan.studioAt(grid::cellAt(studio.centre.x,studio.centre.y))==&studio);
        const auto& plot=plan.plots()[std::size_t(studio.plot)];
        CHECK(plot.news);
        CHECK(plot.parking==town::ParkingUse::None);
    }
}

TEST_CASE("the entire fuel and truck entrance stays open through the kerb lane") {
    const auto& plan=featurePlan42();
    int pumps=0, loading=0;
    for (const auto& plot : plan.plots()) {
        if (plot.zone!=grid::Zone::Industrial && plot.zone!=grid::Zone::Office) continue;
        const auto cell=grid::cellAt(plot.centre.x,plot.centre.y);
        const auto buildings=gen::planCell(plan,cell);
        for (const auto& p : buildings) {
            if (p.plot<0 || &plan.plots()[std::size_t(p.plot)]!=&plot || !p.walk.truck) continue;
            const auto& w=p.walk;
            const auto gate=p.centre+w.at(1);
            CAPTURE(p.plot); CAPTURE(gate.x); CAPTURE(gate.y); CAPTURE(w.verge);
            const gen::Driveways access(plan,cell,buildings);
            CHECK(access.blocked(gate+w.front*5.f,.3f));
            CHECK(access.blocked(gate+w.front*5.f+(w.mouth+1.f)*w.right(),2.f));
            std::vector<gen::Plant> cars;
            for (float lateral : {0.f,w.mouth+1.f}) {
                const auto at=gate+w.front*5.f+lateral*w.right();
                cars.push_back({gen::Model::Sedan,{at.x,0.f,at.y}});
            }
            access.clear(cars);
            CHECK(cars.empty());
            if (p.fuel) {
                ++pumps;
                CHECK(w.start.y == doctest::Approx(p.footprint.max.y));
                float roof = 0.f, floor = 0.f;
                gen::forecourt(p, 0, [&](Surface, glm::vec3 c, glm::vec3 h, bool) {
                    if (h.x > 8.f && h.z > 5.f) roof = std::max(roof, c.y + h.y);
                });
                for (const auto& b : gen::buildingBoxes(p))
                    if (b.half.x > 8.f && b.half.z > 5.f)
                        floor = std::max(floor, b.centre.y + b.half.y - p.base);
                CHECK(roof > 5.f);
                CHECK(floor == doctest::Approx(roof));
            } else ++loading;
        }

    }
    MESSAGE("Fuel stations " << pumps << ", truck entrances " << loading);
    CHECK(pumps>=3);
    CHECK(loading>=8);
}

TEST_CASE("streamed and permanent streets keep clear of residential plots including hedges") {
    const auto& plan = plan42();
    std::set<std::pair<int,int>> cells;
    for (const auto& plot : plan.plots()) {
        const auto c = grid::cellAt(plot.centre.x,plot.centre.y);
        cells.emplace(c.x,c.z);
    }
    int checked=0;
    for (auto [x,z] : cells) {
        const auto view = plan.plotsAt({x,z});
        const auto roads = plan.roadsNear(grid::CellCoord{x,z}, 96.);
        for (const auto& ref : view.plots) {
            const auto& p = *ref.plot;
            if (p.zone != grid::Zone::Residential && !p.park) continue;
            ++checked;
            for (const auto& link : roads.roads) {
                CAPTURE(p.centre.x);
                CAPTURE(p.centre.y);
                CAPTURE(ref.index);
                CAPTURE(link.seedId);
                CHECK(town::footprintClearOfRoad(p.centre,p.front,p.size*.5+town::kPlotGap,*link.road));
            }
        }
    }
    MESSAGE("checked ",checked," yards in ",cells.size()," cells");
    CHECK(checked>100);
}

TEST_CASE("home parking has a car-width exit through the generated fence") {
    const auto& plan = featurePlan42();
    std::set<std::pair<int,int>> cells;
    int bays=0, garages=0, tracks=0, tiled=0, asphalt=0, seams=0;
    for (const auto& plot : plan.plots()) {
        if (plot.zone != grid::Zone::Residential) continue;
        const auto cell = grid::cellAt(plot.centre.x,plot.centre.y);
        if (!cells.emplace(cell.x,cell.z).second) continue;
        const auto buildings = gen::planCell(plan,cell);
        auto cars = gen::parkCars(plan,cell,buildings);
        const gen::Driveways access(plan,cell,gen::buildingsAround(plan,cell));
        access.clear(cars);
        std::vector<Vertex> mesh;
        MeshBuilder m(mesh);
        std::vector<gen::FencePanel> fences;
        gen::addCellFences(m,plan,cell,1,&fences);
        for (const auto& b : buildings) {
            if (b.plot < 0 || (b.type != gen::BuildingType::Victorian && b.type != gen::BuildingType::Villa)) continue;
            const auto& d = b.drive;
            if (d.width <= 0) continue;
            const auto gate = b.centre+d.at(1);
            for (const auto& car : cars) {
                const glm::vec2 at(car.pos.x,car.pos.z);
                if (!d.covers(at-b.centre,0.f) || glm::dot(gate-at,d.front)<0) continue;
                CAPTURE(b.plot);
                const auto half = gen::carHalfExtents(car.model);
                CHECK(std::abs(glm::dot(gate-at,d.right()))+half.x < d.mouth);
                CHECK(glm::dot(gate-at,d.front) > half.z+.8f);
                CHECK(access.blocked(at,.5f));
                CHECK(access.blocked(gate+d.front*4.f,.5f));
                const auto mid = at+d.front*(glm::dot(gate-at,d.front)-.25f);
                float clearance = 100.f;
                for (const auto& panel : fences) {
                    const glm::vec2 a(panel.a.x,panel.a.z), v(panel.b.x-panel.a.x,panel.b.z-panel.a.z);
                    const auto q = a+v*glm::clamp(glm::dot(mid-a,v)/glm::dot(v,v),0.f,1.f);
                    clearance = std::min(clearance,glm::distance(q,mid)-panel.width*.5f);
                }
                CHECK(clearance > half.x+.14f);
                if (b.garage) { ++garages; continue; }
                ++bays;
                const auto world = grid::cellOrigin(cell)+glm::dvec2(gate);
                const auto next = grid::cellAt(world.x,world.y);
                if (next!=cell) {
                    const gen::Driveways adjacent(plan,next,gen::buildingsAround(plan,next));
                    const glm::vec2 mouth(world-grid::cellOrigin(next));
                    std::vector<gen::Plant> objects;
                    for (auto model : {gen::Model::Mailbox,gen::Model::BushA,gen::Model::Sedan}) {
                        const auto point = mouth+d.front*(model==gen::Model::Sedan ? 4.f : -1.f);
                        objects.push_back({model,{point.x,0.f,point.y}});
                    }
                    adjacent.clear(objects);
                    CHECK(objects.empty());
                    ++seams;
                }
                tracks += b.driveSurface()==Material::DirtTrack;
                tiled += b.driveSurface()==Material::Paving;
                asphalt += b.driveSurface()==Material::Asphalt;
            }
        }
        if (bays>=100 && seams && garages) break;
    }
    MESSAGE(bays," open bays, ",garages," garage aprons, ",tracks," tracks, ",tiled," paved, ",asphalt," asphalt, ",seams," across cells");
    CHECK(bays>=50);
    CHECK(garages>0);
    CHECK(tracks>0);
    CHECK(tiled>0);
    CHECK(asphalt>0);
    CHECK(seams>0);
}

TEST_CASE("narrow lots keep the footpath and drive separate or omit the bay") {
    gen::Placement home;
    home.type = gen::BuildingType::Victorian;
    home.footprint = {{-4,-6},{4,5}};
    home.forward = glm::normalize(glm::vec2(.06f,1));
    home.walk.start = {0,5};
    home.walk.gate = {0,8};
    home.walk.width = home.walk.mouth = .8f;
    gen::planSideDrive(home,0,6);
    CHECK(home.drive.width==0);
    gen::planSideDrive(home,-.8f,7);
    REQUIRE(home.drive.width>0);
    CHECK(home.drive.gate.x<0);
    CHECK(home.drive.gate.x-home.drive.width > -7.8f);
    CHECK(home.drive.start.x+home.drive.width < -4.3f);
}

TEST_CASE("warehouse forecourts keep a clear gate and cross aisle") {
    const auto& plan=featurePlan42();
    int sites=0,pads=0,huts=0,bays=0;
    for (const auto& plot : plan.plots()) {
        if (plot.zone!=grid::Zone::Industrial) continue;
        const auto cell=grid::cellAt(plot.centre.x,plot.centre.y);
        for (const auto& b : gen::planCell(plan,cell)) {
            if (b.plot!=int(&plot-plan.plots().data()) || b.fuel || b.type!=gen::BuildingType::Warehouse) continue;
            ++sites;
            if (!b.worksParking()) continue;
            ++pads;
            huts+=b.gatehouse();
            CHECK(b.driveSurface()==Material::Asphalt);
            gen::worksBays(b,[&](float x,float z,float,bool) {
                ++bays;
                CHECK(std::abs(x)+1.5f<plot.size.x*.5);
                CHECK(std::abs(x)-1.5f>4.f);
                CHECK(z-3.15f-b.footprint.max.y>=5.f);
                CHECK_FALSE((b.gatehouse() && x>0 && x<8.f));
            });
        }
    }
    MESSAGE(sites << " industrial halls, " << pads << " parking courts, " << huts << " huts, " << bays << " bays");
    CHECK(pads>0);
    CHECK(huts>0);
}
