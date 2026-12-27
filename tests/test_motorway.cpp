#include "gen/colliders.hpp"
#include "motorway.hpp"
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

    // Run the same grade with tyre suspension, steering and the traffic brake model.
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
    int spans=0,under=0,slips=0;
    for (const auto& v : net.viaducts) {
        if (!v.crossing) continue;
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
        const auto mid=ramp.pts[ramp.pts.size()/2];
        const auto nearby=plan.roadsNear(mid-350.,mid+350.);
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
    CHECK(spans>0);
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
