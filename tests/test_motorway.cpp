#include "gen/colliders.hpp"
#include "motorway.hpp"
#include "esplanade.hpp"
#include "interchange_coverage.hpp"
#include "village_access.hpp"
#include "village_connections.hpp"
#include "gen/embankment.hpp"
#include "road_demo.hpp"
#include "gen/road_stop.hpp"
#include "gen/cell.hpp"
#include "gen/parking.hpp"
#include "service_sites.hpp"
#include "physics.hpp"
#include "road_mesh_samples.hpp"
#include "traffic/driver.hpp"
#include "traffic/lanes.hpp"
#include "vehicle.hpp"
#include <doctest.h>
#include <cmath>
TEST_CASE("motorway: both seed 42 hillside bends support four lanes and continuous paint") {
    const glm::dvec2 hill(-3415., 4520.);
    road_mesh_test::RoadMeshes mesh;
    const auto& roads = mesh.plan.roads().roads;
    const auto it = std::find_if(roads.begin(), roads.end(), [&](const town::Road& r) {
        return r.kind == town::RoadKind::Highway && std::any_of(r.pts.begin(), r.pts.end(),
            [&](auto p) { return glm::distance(hill, p) < 20.; });
    });
    REQUIRE(it != roads.end());
    const town::Road& road = *it;
    phys::World world;
    const auto cell = grid::cellAt(hill.x, hill.y);
    for (int z = -1; z <= 1; ++z)
        for (int x = -1; x <= 1; ++x)
            world.addStatic(gen::cellColliders(mesh.plan, {cell.x + x, cell.z + z}));

    double radius = 1e9, steepest = 0., distance = 0.;
    float paintError = 0., tyreError = 0.;
    int tyres = 0, stripes = 0, dashed = 0;
    for (std::size_t i = 1; i < road.pts.size(); ++i) {
        const auto a = road.pts[i - 1], b = road.pts[i];
        const double len = glm::distance(a, b);
        const double start = distance;
        distance += len;
        if (len < 1e-6 || glm::distance(hill, town::closestOnSegment(hill, a, b)) > 85.) continue;
        const auto u = town::motorwaySection(road, i - 1), v = town::motorwaySection(road, i);
        const auto dir = (b - a) / len;
        CHECK(std::abs(glm::dot(dir, v - u)) * .5 * road.width < len);
        if (i + 1 < road.pts.size() && glm::distance(hill, b) < 85.) {
            const auto next = glm::normalize(road.pts[i + 1] - b);
            const double turn = std::acos(std::clamp(glm::dot(next, dir), -1., 1.));
            if (turn > .001) radius = std::min(radius, std::min(len, glm::distance(b, road.pts[i + 1])) /
                                                        (2. * std::tan(turn * .5)));
            MESSAGE("section ", b.x, ",", b.y, " side ", v.x, ",", v.y, " height ", road.gradeAt(distance));
        }
        const int steps = int(std::ceil(len / .25));
        for (const double lane : {-6.75, -3.25, 3.25, 6.75}) {
            for (const double offset : {lane - .8, lane + .8}) {
                float last = 0.f;
                const double step = glm::distance(a + u * offset, b + v * offset) / steps;
                for (int j = 0; j <= steps; ++j) {
                    const double f = double(j) / steps;
                    const auto p = glm::mix(a + u * offset, b + v * offset, f);
                    if (glm::distance(p, hill) > 85.) {
                        last = 0.f;
                        continue;
                    }
                    REQUIRE(mesh.covered(p, Material::Asphalt));
                    const float y = mesh.top;
                    const float contact = world.groundBelow(p.x, p.y, y + 1.f, y - 1.f);
                    tyreError = std::max(tyreError, std::abs(y - contact));
                    if (last != 0.f) steepest = std::max(steepest, std::abs(y - last) / step);
                    last = y;
                    ++tyres;
                }
            }
        }
        for (int j = 0; j < steps; ++j) {
            const double f = (j + .5) / steps;
            const auto centre = glm::mix(a, b, f), side = glm::mix(u, v, f);
            if (glm::distance(centre, hill) > 85.) continue;
            for (const double line : {-8.5, -5., -1.5, 1.5, 5., 8.5}) {
                const bool dash = std::abs(line) == 5.;
                if (dash && std::fmod(start + len * f, 12.) > 3.) continue;
                for (const double offset : {line - .06, line + .06}) {
                    const auto p = centre + side * offset;
                    REQUIRE(mesh.covered(p, Material::Asphalt));
                    const float y = mesh.top;
                    REQUIRE(mesh.covered(p, Material::TrimPaint));
                    paintError = std::max(paintError, std::abs(mesh.top - y - .03f));
                    ++stripes;
                    if (dash) ++dashed;
                }
            }
        }
    }
    MESSAGE("minimum local radius ", radius, " m, max wheel grade ", steepest, ", tyre samples ", tyres,
            ", contact error ", tyreError, " m, paint samples ", stripes, ", lift error ", paintError, " m");
    CHECK(radius > 24.);
    CHECK(steepest < .125);
    CHECK(tyres > 4000);
    CHECK(stripes > 4000);
    CHECK(dashed > 300);
    CHECK(tyreError < .002f);
    CHECK(paintError < .001f);

    const auto lanes = traffic::buildLanes(mesh.plan);
    const auto drive = [&](glm::dvec2 from, glm::dvec2 heading, glm::dvec2 to) {
        double s = 0.;
        const int lane = lanes.nearest(from, glm::normalize(heading), 12., s);
        REQUIRE(lane >= 0);
        const auto& path = lanes.lanes[std::size_t(lane)];
        const auto start = path.point(s), dir = path.dir(s);
        const auto spec = gen::carSpec(gen::Model::Sedan);
        const auto height = lanes.height(lane, start);
        REQUIRE(height.has_value());
        phys::Vehicle car(world, spec, {float(start.x), float(*height) + .3f, float(start.y)},
                          float(std::atan2(dir.x, dir.y)));
        traffic::Driver driver(lanes, lane, s, spec.wheelbase, 5);
        double closest = 1e9;
        bool passed = false;
        int ticks = 0;
        for (; ticks < 60 * 50; ++ticks) {
            const auto body = car.body(1.f);
            traffic::Sense sense;
            sense.pos = {body[3].x, body[3].z};
            sense.forward = glm::normalize(glm::vec2(body[2].x, body[2].z));
            sense.speed = car.forwardSpeed();
            sense.upright = body[1].y > .7f;
            REQUIRE(sense.upright);
            const glm::dvec2 position(sense.pos);
            REQUIRE(mesh.covered(position, Material::Asphalt));
            REQUIRE(std::abs(body[3].y - mesh.top) < 1.8f);
            passed |= glm::distance(position, hill) < 15.;
            closest = std::min(closest, glm::distance(position, to));
            if (closest < 12.) break;
            car.drive(driver.update(sense, phys::World::kStep), phys::World::kStep);
            world.step();
            car.afterStep();
        }
        MESSAGE("drive from ", from.x, " finished after ", ticks, " ticks, nearest to finish ", closest);
        CHECK(passed);
        CHECK(closest < 12.);
    };
    const glm::dvec2 bottom(-3342., 4507.), top(-3500., 4503.);
    drive(bottom, {-1., 1.}, top);
    drive(top, {1., -.5}, bottom);
}

TEST_CASE("motorway: town connectors and short junction pins retain both carriageways on seed 42") {
    for (const auto& road : plan42().roads().roads) {
        if (road.kind != town::RoadKind::Highway) continue;
        for (std::size_t i = 1; i < road.pts.size(); ++i) {
            const auto d = road.pts[i] - road.pts[i - 1];
            const double length = glm::length(d);
            if (length < 1e-6) continue;
            const auto a = town::motorwaySection(road, i - 1), b = town::motorwaySection(road, i);
            const auto side = glm::dvec2(-d.y, d.x) / length;
            CAPTURE(road.pts[i].x);
            CAPTURE(road.pts[i].y);
            CHECK(glm::dot(a, side) > .99);
            CHECK(glm::dot(b, side) > .99);
            CHECK(.5 * road.width * std::abs(glm::dot(b - a, d / length)) < length);
        }
    }
}

TEST_CASE("motorway: through crossings have separate levels and directional diamond ramps") {
    const auto& plan=plan42();
    const auto& net=plan.roads();
    const auto graph=traffic::buildLanes(plan);
    motorway_test::coverage(net,graph);
    int spans=0,under=0,slips=0;
    for (const auto& v : net.viaducts) {
        if (!motorway_test::motorwayCrossing(plan,v)) continue;
        ++spans;
        const auto& h=net.roads[v.road];
        REQUIRE(h.kind==town::RoadKind::Highway);
        for (double s : v.under) {
            ++under;
            REQUIRE(v.clearUnder(s));
            double arc=0.;
            for (std::size_t i=1;i<h.pts.size();++i) {
                const auto a=h.pts[i-1], b=h.pts[i];
                const double len=glm::distance(a,b);
                arc+=len;
                if (arc<s || len==0.) continue;
                const auto p=b+(a-b)*((arc-s)/len);
                CAPTURE(p.x);
                CAPTURE(p.y);
                const double top=town::surfaceHeight(plan.island(),net,int(v.road),p);
                bool found=false;
                for (std::size_t j=0;j<net.roads.size();++j) {
                    if (j==v.road || !net.near(j,p,.5)) continue;
                    for (auto q : net.roads[j].pts) if (glm::distance(q,p)<.5) {
                        CHECK(std::find(h.pts.begin(),h.pts.end(),q)==h.pts.end());
                        const double below=town::surfaceHeight(plan.island(),net,int(j),q);
                        CHECK(top-below-town::kDeckDepth>=town::kClearance);
                        found=true;
                    }
                }
                CHECK(found);
                break;
            }
        }
    }
    for (std::size_t j=0;j<net.roads.size();++j) {
        const auto& ramp=net.roads[j];
        if (!ramp.slip) continue;
        ++slips;
        CAPTURE(j);
        for (const auto p : {ramp.pts.front(),ramp.pts.back()}) {
            bool joined=false;
            for (const auto& r:net.roads) if (!r.slip && std::find(r.pts.begin(),r.pts.end(),p)!=r.pts.end()) joined=true;
            CHECK(joined);
        }
        REQUIRE(ramp.pts.size()>=16);
        const auto& bounds=net.bounds[j];
        const auto nearby=plan.roadsNear(bounds.lo-1.,bounds.hi+1.);
        for (const auto& track:plan.tracks()) {
            if (glm::any(glm::lessThan(bounds.hi,track.lo)) || glm::any(glm::lessThan(track.hi,bounds.lo))) continue;
            for (std::size_t k=1;k<track.pts.size();++k) for (std::size_t n=1;n<ramp.pts.size();++n)
                REQUIRE_FALSE(town::segmentCross(track.pts[k-1],track.pts[k],ramp.pts[n-1],ramp.pts[n]));
        }
        for (const auto& ref : nearby.roads) {
            if (ref.seedId<net.roads.size()) continue;
            const auto& pts=ref.road->pts;
            for (std::size_t k=1;k<pts.size();++k)
                for (std::size_t n=1;n<ramp.pts.size();++n)
                    REQUIRE_FALSE(town::segmentCross(pts[k-1],pts[k],ramp.pts[n-1],ramp.pts[n]));
        }
        int lanes=0;
        for (const auto& lane : graph.lanes) {
            if (lane.link || lane.road!=int(j)) continue;
            ++lanes;
            CHECK_FALSE(lane.next.empty());
            CHECK(glm::distance(lane.pts.front(),ramp.pts.front())<16.);
            CHECK(glm::distance(lane.pts.back(),ramp.pts.back())<16.);
        }
        CHECK(lanes==1);
    }
    MESSAGE(spans," new viaducts carrying highways over ",under," crossings, ",slips," slip roads");
    CHECK(spans>=140);
    CHECK(under>=spans);
    CHECK(slips>=4);
    CHECK(slips%4==0);
}

TEST_CASE("motorway: retain the only road link when a bridge has no room for exits") {
    const auto& plan=plan42();
    const auto& field=plan.airfields().front();
    const auto p=field.centre;
    town::RoadNet net;
    net.roads.push_back({town::RoadKind::Highway,town::kHighwayWidth,0.,-1,false,
                         {field.at(-400.,0.),p,field.at(400.,0.)}});
    net.roads.push_back({town::RoadKind::Arterial,10.,0.,-1,false,
                         {field.at(0.,-42.),p,field.at(0.,42.)}});
    town::addInterchanges(net,plan.island());
    CHECK(net.viaducts.empty());
    CHECK(net.roads.size()==2);
    CHECK(net.roads[0].pts[1]==net.roads[1].pts[1]);
}

TEST_CASE("motorway: village strip near the December driving capture") {
    const auto& plan=plan42();
    const glm::dvec2 eye(-19190.1,6368.8);
    const auto c=grid::cellAt(eye.x,eye.y);
    road_mesh_test::RoadMeshes mesh;
    int hits=0, walks=0, lanes=0;
    for(int z=c.z-3;z<=c.z+3;++z) for(int x=c.x-3;x<=c.x+3;++x) {
        const auto nearby=plan.roadsNear(grid::CellCoord{x,z},45.);
        const auto& v=mesh.cell({x,z}).v;
        for(std::size_t i=0;i<v.size();i+=3) {
            if(v[i].material!=unsigned(Material::Paving) || v[i].normal.y<.5f) continue;
            const auto m=(v[i].pos+v[i+1].pos+v[i+2].pos)/3.f;
            const auto q=grid::cellOrigin({x,z})+glm::dvec2(m.x,m.z);
            ++walks;
            if(mesh.covered(q,Material::Asphalt) && m.y>mesh.top && m.y-mesh.top<.5f) {
                ++hits;
                double depth=-10.;
                for(const auto& ref:nearby.roads) {
                    const auto& r=*ref.road;
                    for(std::size_t k=1;k<r.pts.size();++k) {
                        auto a=r.pts[k-1],b=r.pts[k];
                        if(glm::dot(b-a,q-a)<=0. || glm::dot(a-b,q-b)<=0.) continue;
                        const double offset=town::segmentDistance(q,a,b);
                        if (town::esplanade::divided(r)) {
                            const town::esplanade::Block block(a,b,town::esplanade::curbside(r));
                            const double t=glm::dot(q-block.from,block.forward);
                            if (block.active() && t>=0. && t<=block.length) {
                                depth=std::max(depth,town::esplanade::roadway*.5-std::abs(offset-block.travel()));
                                continue;
                            }
                        }
                        depth=std::max(depth,r.width*.5-offset);
                    }
                }
                if(depth>.2 && ++lanes<12) MESSAGE("paving ",q.x," ",q.y," depth ",depth);
            }
        }
    }
    MESSAGE(walks," sidewalk triangles ",hits," overlaps ",lanes," in lanes");
    CHECK(walks>0);
    CHECK(lanes==0);
    const town::RuralNetwork graph(plan);
    const auto costs=graph.motorwayDistance();
    double total=0.,worst=0.;
    int n=0,m=0;
    for(int k:graph.villages) if(glm::distance(eye,graph.nodes[k].p)<30000. && costs[k]<1e19) {
        total+=costs[k]; worst=std::max(worst,costs[k]); ++n;
        if(costs[k]>10000.) ++m;
    }
    REQUIRE(n>0);
    CHECK(total/n<7000.);
    CHECK(worst<20000.);
    MESSAGE(graph.villages.size()," villages total, ",n," local, mean motorway access ",total/n,", worst ",worst,", above 10km ",m);
}

TEST_CASE("railway: high fill stops outside the train envelope") {
    town::Railway r;
    r.pts={{100,100},{120,100},{120,120},{100,120}};
    r.height.assign(4,5.f); r.bridge.assign(4,0);
    r.index[grid::key({0,0})]={0,1,2,3};
    CHECK(gen::railLimit(r,{110,80},{0,1},18.,34.)<14.);
    CHECK(gen::railLimit(r,{110,80},{0,1},3.,34.)==34.);
}

TEST_CASE("village services: shared forecourts have drivable approaches, marked bays and parked cars") {
    const auto& plan=plan42();
    town::RuralNetwork g(plan);
    std::vector<town::RuralNetwork::Cost> sources;
    std::vector<double> distance(g.nodes.size(),1e20);
    REQUIRE_FALSE(plan.stops().empty());
    int built=0;
    for(const auto& site:plan.stops()) {
        if(!gen::stopClear(plan,site,grid::cellAt(site.centre.x,site.centre.y))) continue;
        ++built;
        const auto& road=plan.roads().roads[site.road];
        const auto a=road.pts[site.segment-1],b=road.pts[site.segment];
        for(auto q:{a,b}) sources.emplace_back(.5*glm::distance(a,b),g.ids.at(town::JunctionKey(q)));
        CHECK(road.kind==town::RoadKind::Arterial);
        CHECK_FALSE(plan.nearRail(site.centre,40.));
        for(auto h:site.joins) CHECK(std::abs(h)<1.11f);
    }
    const auto selected=std::find_if(plan.stops().begin(),plan.stops().end(),[&](const auto& stop){
        return gen::stopClear(plan,stop,grid::cellAt(stop.centre.x,stop.centre.y));
    });
    REQUIRE(selected!=plan.stops().end());
    const auto& site=*selected;
    const auto c=grid::cellAt(site.centre.x,site.centre.y);
    const auto lots=gen::planCell(plan,c);
    const auto it=std::find_if(lots.begin(),lots.end(),[](auto& p){return p.services;});
    REQUIRE(it!=lots.end());
    CHECK(gen::buildingBoxes(*it).size()>30);
    int bays=0;
    gen::stopBays([&](float,float){++bays;});
    CHECK(bays==51);
    CHECK(gen::parkCars(plan,c,lots).size()>5);
    g.relax(distance,sources);
    int clusters=0,served=0;
    for(int id:g.villages) {
        if(std::none_of(g.villages.begin(),g.villages.end(),[&](int j){
            return id!=j && glm::distance(g.nodes[j].p,g.nodes[id].p)<16000.;
        })) continue;
        ++clusters;
        served+=distance[id]<=town::kServiceDrive;
    }
    const auto proposed=std::count_if(plan.stops().begin(),plan.stops().end(),[](auto& s){return s.fallbackFor<0;});
    CHECK(built<=proposed);
    MESSAGE(built," of ",proposed," stops, ",served," of ",clusters," clustered villages within 18 km by road");
    CHECK(served>clusters*.93);
}

TEST_CASE("road demo: follows lane joins and eases off on empty country straights") {
    const auto& plan=plan42();
    RoadDemo demo(plan,{0.,0.});
    REQUIRE(demo.ready());
    Camera camera;
    demo.advance(camera,0.);
    double peak=0.,rise=0.;
    for(int i=0;i<2400;++i) {
        const auto before=camera.precisePosition();
        demo.advance(camera,.05);
        const auto after=camera.precisePosition();
        REQUIRE(glm::distance(glm::dvec2(before.x,before.z),glm::dvec2(after.x,after.z))<2.22);
        REQUIRE(after.y>=plan.island().ground({after.x,after.z})+3.1);
        REQUIRE(std::isfinite(camera.pitch+camera.yaw));
        peak=std::max(peak,demo.speed());
        rise=std::max(rise,std::abs(after.y-before.y));
    }
    MESSAGE("demo ",demo.distance()," m in 120 seconds, max speed ",peak," m/s, largest vertical step ",rise);
    CHECK(peak>16.);
    CHECK(demo.distance()>1000.);
    traffic::Lane empty;
    empty.speed=24.f;
    empty.pts={{0,0},{1000,0}};
    traffic::measure(empty);
    CHECK(RoadDemo::cruising(empty,500.)==9.);
    CHECK(RoadDemo::cruising(empty,50.)>35.);
}
