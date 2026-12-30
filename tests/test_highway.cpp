#include "gen/colliders.hpp"
#include "highway_alignment.hpp"
#include "gen/road_mesh.hpp"
#include "gen/viaduct.hpp"
#include "plan.hpp"
#include "physics.hpp"
#include "traffic/driver.hpp"
#include "traffic/lanes.hpp"
#include "vehicle.hpp"
#include "road_mesh_samples.hpp"
#include "shared_plan.hpp"

#include <doctest.h>

#include <algorithm>
#include <cmath>

using namespace town;

namespace {

std::vector<double> arcs(const Road& r) {
    std::vector<double> at{0.0};
    for (std::size_t i = 1; i < r.pts.size(); ++i) at.push_back(at.back() + glm::length(r.pts[i] - r.pts[i - 1]));
    return at;
}

}              

TEST_CASE("highway: a main road into town, over the streets it crosses on a viaduct, no junctions there") {
    for (std::uint64_t seed : {42ull, 7ull}) {
        CAPTURE(seed);
        const town::Plan& plan = planOf(seed);
        const RoadNet& net = plan.roads();
        REQUIRE(std::count_if(net.viaducts.begin(), net.viaducts.end(), [](const auto& v) { return !v.localSpan(); }) == 2);
        CHECK_FALSE(net.viaducts[0].bridge);
        const Viaduct& v = net.viaducts[0];
        const Road& h = net.roads[v.road];
        CHECK(h.kind == RoadKind::Highway);
        CHECK(h.width == kHighwayWidth);
        CHECK(h.hood < 0);
        int highways = 0;
        for (const Road& r : net.roads) highways += r.kind == RoadKind::Highway && r.town == 0;
        CHECK(highways == 1);                                                     
        const std::vector<double> at = arcs(h);
        CHECK(v.s0 >= 10.0);
        CHECK(v.s1 <= at.back() - 10.0);
        CHECK((v.s0 < v.a0 && v.a0 < v.a1 && v.a1 < v.s1));
        REQUIRE(!v.under.empty());
                                                                                             
        int under = 0;
        for (std::size_t j = 0; j < net.roads.size(); ++j) {
            if (j == v.road) continue;
            const Road& o = net.roads[j];
            for (const glm::dvec2& q : o.pts) {
                const double s = arcLength(h, q);
                bool on = false;                                                                    
                for (const glm::dvec2& hp : h.pts) on = on || glm::length(q - hp) < 1e-6;
                if (on) CHECK_FALSE(v.over(s));                                   
            }
            for (std::size_t k = 1; k < h.pts.size(); ++k)
                for (std::size_t m = 1; m < o.pts.size(); ++m)
                    if (const auto x = segmentCross(h.pts[k - 1], h.pts[k], o.pts[m - 1], o.pts[m])) {
                        const double s = at[k - 1] + x->x * (at[k] - at[k - 1]);
                        if (!v.over(s)) continue;
                        ++under;
                        CHECK(v.clearUnder(s));
                    }
        }
        CHECK(under >= int(v.under.size()));
    }
}

TEST_CASE("highway: the deck ramps on gentle grades to 6 m over the street and back down") {
    const town::Plan& plan = plan42();
    const terrain::Island& island = plan.island();
    const RoadNet& net = plan.roads();
    const Viaduct& v = net.viaducts[0];
    const Road& h = net.roads[v.road];
                                                                 
    for (std::size_t j = 0; j < net.roads.size(); ++j) {
        const Road& o = net.roads[j];
        if (j == v.road) continue;
        for (std::size_t k = 1; k < h.pts.size(); ++k)
            for (std::size_t m = 1; m < o.pts.size(); ++m)
                if (const auto x = segmentCross(h.pts[k - 1], h.pts[k], o.pts[m - 1], o.pts[m])) {
                    const glm::dvec2 p = glm::mix(h.pts[k - 1], h.pts[k], x->x);
                    const double s = arcLength(h, p);
                    if (!v.over(s)) continue;
                                                                                      
                    for (double off = -o.halfCorridor(); off <= o.halfCorridor(); off += 1.0) {
                        const glm::dvec2 d = glm::normalize(o.pts[m] - o.pts[m - 1]), q = p + glm::dvec2(-d.y, d.x) * off;
                        const double hs = arcLength(h, q);
                        CHECK(v.top(hs, town::roadHeight(island, q)) - kDeckDepth - town::roadHeight(island, q) >= kClearance - 0.05);
                    }
                }
    }
                                                                                           
                
    const auto even = [&](double s) { return v.h0 + (v.h1 - v.h0) * (s - v.s0) / (v.s1 - v.s0); };
    double steepest = 0.0, last = 0.0;
    for (double s = v.s0 - 20.0; s <= v.s1 + 20.0; s += 2.0) {
        const double t = v.top(s, even(s));
        if (s > v.s0 - 20.0) steepest = std::max(steepest, std::abs(t - last) / 2.0);
        last = t;
    }
    MESSAGE("steepest grade ", steepest * 100.0, " %, rise ", v.rise, " m");
    CHECK(steepest <= 0.07);
    CHECK(v.top(v.s0, 10.0) == doctest::Approx(10.0));
    CHECK(v.top(v.s1, 10.0) == doctest::Approx(10.0));
    CHECK(v.top((v.s0 + v.s1) * 0.5, even((v.s0 + v.s1) * 0.5)) > even((v.s0 + v.s1) * 0.5) + kClearance);
}

TEST_CASE("highway: road meshes, structure and lanes follow the deck; streets run on beneath") {
    const town::Plan& plan = plan42();
    const RoadNet& net = plan.roads();
    const Viaduct& v = net.viaducts[0];
    const Road& h = net.roads[v.road];
    const double s = v.under[0];
    glm::dvec2 p(0.0);
    {
        const std::vector<double> at = arcs(h);
        for (std::size_t k = 1; k < h.pts.size(); ++k)
            if (at[k] >= s) {
                p = glm::mix(h.pts[k - 1], h.pts[k], (s - at[k - 1]) / (at[k] - at[k - 1]));
                break;
            }
    }
    const grid::CellCoord cell = grid::cellAt(p.x, p.y);
    const double ground = plan.island().ground(p);
                                                                             
    std::vector<Vertex> roads;
    gen::addRoads(roads, plan, cell, 0);
    const glm::dvec2 o = grid::cellOrigin(cell);
    bool high = false, low = false;
    for (const Vertex& x : roads) {
        if (x.material != std::uint32_t(Material::Asphalt) || glm::length(o + glm::dvec2(x.pos.x, x.pos.z) - p) > 15.0) continue;
        high = high || x.pos.y > ground + kClearance + kDeckDepth - 0.5;
        low = low || x.pos.y < ground + 1.0;
    }
    CHECK(high);
    CHECK(low);
                                                                           
    std::size_t total = 0;
    for (int lod = 0; lod < 3; ++lod)
        for (int dz = -1; dz <= 1; ++dz)
            for (int dx = -1; dx <= 1; ++dx) {
                std::vector<Vertex> s3;
                gen::addViaducts(s3, plan, {cell.x + dx, cell.z + dz}, lod);
                CHECK(s3.size() % 3 == 0);
                total += s3.size();
            }
    CHECK(total > 300);
                                                                                       
    const traffic::Lanes lanes = traffic::buildLanes(plan);
    int deck = 0, street = 0;
    for (std::size_t i = 0; i < lanes.lanes.size(); ++i) {
        const traffic::Lane& l = lanes.lanes[i];
        if (l.link) continue;
        for (const glm::dvec2& q : l.pts) {
            if (glm::length(q - p) > 12.0) continue;
            const double y = *lanes.height(int(i), q);
            if (l.road == int(v.road)) deck += y > ground + kClearance;
            else street += y < ground + 1.0;
        }
    }
    CHECK(deck > 0);
    CHECK(street > 0);
}

TEST_CASE("highway: piers about 30 m apart, clear of the roads beneath; less at coarser LODs") {
    const town::Plan& plan = plan42();
    const RoadNet& net = plan.roads();
    const Viaduct& v = net.viaducts[0];
    const Road& h = net.roads[v.road];
    REQUIRE(v.piers.size() >= 3);
    std::vector<double> stops{v.a0};
    stops.insert(stops.end(), v.piers.begin(), v.piers.end());
    stops.push_back(v.a1);
    for (std::size_t i = 1; i < stops.size(); ++i) {
        CHECK(stops[i] - stops[i - 1] > 12.0);
        CHECK(stops[i] - stops[i - 1] < 48.0);
    }
    const std::vector<double> at = arcs(h);
    for (const double s : v.piers) {
        std::size_t k = 1;
        while (k + 1 < at.size() && at[k] < s) ++k;
        const glm::dvec2 d = glm::normalize(h.pts[k] - h.pts[k - 1]), n(-d.y, d.x);
        const glm::dvec2 c = h.pts[k - 1] + d * (s - at[k - 1]);
        for (const double off : kPierColumns)
            for (std::size_t j = 0; j < net.roads.size(); ++j) {
                if (j == v.road) continue;
                const Road& o = net.roads[j];
                for (std::size_t m = 1; m < o.pts.size(); ++m)
                    CHECK(segmentDistance(c + n * off, o.pts[m - 1], o.pts[m]) >= o.halfCorridor() + kColumnRadius);
            }
    }
                                                                  
    CHECK(v.junctions.size() >= 2);
    std::size_t count[3] = {0, 0, 0};
    for (int z = -2; z <= 3; ++z)
        for (int x = -6; x <= -2; ++x)
            for (int lod = 0; lod < 3; ++lod) {
                std::vector<Vertex> out;
                gen::addViaducts(out, plan, {x, z}, lod);
                CHECK(out.size() % 3 == 0);
                for (const Vertex& p : out) CHECK(std::isfinite(p.pos.y));
                count[lod] += out.size();
            }
    MESSAGE("viaduct vertices by LOD: ", count[0], " ", count[1], " ", count[2]);
    CHECK(count[0] > 3000);
    CHECK(count[2] < count[0] / 2);
}

TEST_CASE("highway: traffic drives over the viaduct and under it on the street") {
    const town::Plan& plan = plan42();
    const RoadNet& net = plan.roads();
    const Viaduct& v = net.viaducts[0];
    const Road& h = net.roads[v.road];
                                                    
    glm::dvec2 p(0.0), along(0.0);
    for (std::size_t j = 0; j < net.roads.size() && along == glm::dvec2(0.0); ++j)
        for (std::size_t k = 1; j != v.road && k < h.pts.size(); ++k)
            for (std::size_t m = 1; m < net.roads[j].pts.size(); ++m)
                if (const auto x = segmentCross(h.pts[k - 1], h.pts[k], net.roads[j].pts[m - 1], net.roads[j].pts[m]);
                    x && v.over(arcLength(h, glm::mix(h.pts[k - 1], h.pts[k], x->x)))) {
                    p = glm::mix(h.pts[k - 1], h.pts[k], x->x);
                    along = glm::normalize(net.roads[j].pts[m] - net.roads[j].pts[m - 1]);
                }
    REQUIRE(along != glm::dvec2(0.0));
    const double ground = plan.island().ground(p);

    phys::World w;
    const grid::CellCoord at = grid::cellAt(p.x, p.y);
    for (int dz = -1; dz <= 1; ++dz)
        for (int dx = -1; dx <= 1; ++dx) w.addStatic(gen::cellColliders(plan, {at.x + dx, at.z + dz}));
    const traffic::Lanes lanes = traffic::buildLanes(plan);
    const glm::dvec2 hd = glm::normalize(h.pts.back() - h.pts.front());

                                                                                                
                                                                                               
    const auto drive = [&](glm::dvec2 dir, double& lo, double& hi) {
        double s = 0.0;
        const int lane = lanes.nearest(p, dir, 10.0, s);
        REQUIRE(lane >= 0);
        s = std::max(s - 30.0, 1.0);
        const glm::dvec2 start = lanes.lanes[std::size_t(lane)].point(s), d = lanes.lanes[std::size_t(lane)].dir(s);
        const gen::CarSpec spec = gen::carSpec(gen::Model::Sedan);
        phys::Vehicle car(w, spec, {float(start.x), float(*lanes.height(lane, start)) + 0.3f, float(start.y)}, float(std::atan2(d.x, d.y)));
        traffic::Driver driver(lanes, lane, s, spec.wheelbase, 5);
        lo = 1e9, hi = -1e9;
        bool upright = true;
        for (int i = 0; i < 60 * 12; ++i) {
            const glm::mat4 b = car.body(1.0f);
            traffic::Sense sense;
            sense.pos = {b[3].x, b[3].z};
            sense.forward = glm::normalize(glm::vec2(b[2].x, b[2].z));
            sense.speed = car.forwardSpeed();
            sense.upright = b[1].y > 0.5f;
            upright = upright && sense.upright;
            car.drive(driver.update(sense, phys::World::kStep), phys::World::kStep);
            w.step();
            car.afterStep();
            if (glm::length(glm::dvec2(sense.pos) - p) < 10.0) lo = std::min(lo, double(b[3].y)), hi = std::max(hi, double(b[3].y));
        }
        return upright;
    };
    double lo = 0.0, hi = 0.0;
    CHECK(drive(hd, lo, hi));
    MESSAGE("over: ", lo - ground, " .. ", hi - ground, " m above the ground");
    CHECK(lo > ground + kClearance + kDeckDepth - 0.5);                                   
    CHECK(drive(along, lo, hi));
    MESSAGE("under: ", lo - ground, " .. ", hi - ground, " m above the ground");
    CHECK(hi < ground + 2.0);                                  
    CHECK(lo > ground - 1.0);
}

TEST_CASE("the strait's bridge: high over the sea, gentle ramps, two pylons over an open main span, joined to the roads") {
    for (std::uint64_t seed : {42ull, 7ull}) {
        CAPTURE(seed);
        const Plan& plan = planOf(seed);
        const RoadNet& net = plan.roads();
        const terrain::Island& island = plan.island();
        int bridges = 0;
        for (const Viaduct& v : net.viaducts) {
            if (!v.bridge) continue;
            ++bridges;
            const Road& r = net.roads[v.road];
            const double len = glm::length(r.pts.back() - r.pts.front());
            CHECK(v.s1 == doctest::Approx(len));
                                                            
            for (const glm::dvec2 end : {r.pts.front(), r.pts.back()}) {
                int shared = 0;
                for (const Road& o : net.roads)
                    shared += &o != &r && o.grade && std::find(o.pts.begin(), o.pts.end(), end) != o.pts.end();
                CHECK(shared >= 1);                                                               
            }
            const glm::dvec2 d = (r.pts.back() - r.pts.front()) / len;
            double prev = v.top(0.0, roadHeight(island, r.pts.front())), steepest = 0.0;
            int sea = 0;
            for (double s = 8.0; s <= len; s += 8.0) {
                const glm::dvec2 p = r.pts.front() + d * s;
                const double top = v.top(s, roadHeight(island, p));
                steepest = std::max(steepest, std::abs(top - prev) / 8.0);
                prev = top;
                CHECK(top >= island.ground(p));
                if (island.shore(p) < 0.0) {
                    ++sea;
                    CHECK(top >= kBridgeClear + kDeckDepth - 1e-6);
                }
            }
            MESSAGE("bridge " << int(len) << " m, " << sea * 8 << " m over the sea, steepest " << steepest << ", " << v.piers.size() << " piers");
            CHECK(sea * 8 > 1500);
            CHECK(steepest < 0.11);                                   
            REQUIRE(v.pylons.size() == 2);
            CHECK(v.pylons[1] - v.pylons[0] == doctest::Approx(kMainSpan));
            for (const double s : v.pylons) CHECK(island.shore(r.pts.front() + d * s) < 0.0);
            CHECK(v.piers.size() > 20);
            for (const double s : v.piers) CHECK((s < v.pylons[0] || s > v.pylons[1]));
        }
        CHECK(bridges == 1);
    }
}

TEST_CASE("the seed 42 highway entrance has continuous pavement through all three mouths") {
    road_mesh_test::RoadMeshes mesh;
    const glm::dvec2 node(-134.056, 635.263);
    const std::array<glm::dvec2, 3> arms{{{-113.830, -62.126}, {-83.533, 103.342}, {9.242, 13.060}}};
    for (std::size_t first = 0; first < arms.size(); ++first) {
        const auto start = node + 12.0 * glm::normalize(arms[first]);
        for (std::size_t second = first + 1; second < arms.size(); ++second) {
            const auto end = node + 12.0 * glm::normalize(arms[second]);
            for (const double offset : {-2.0, 0.0, 2.0}) {
                float previous = 0.0f;
                for (int i = 0; i <= 200; ++i) {
                    const double t = i / 200.0;
                    const auto a = glm::mix(start, node, t), b = glm::mix(node, end, t);
                    const auto d = glm::normalize(b - a);
                    const auto p = glm::mix(a, b, t) + offset * glm::dvec2(-d.y, d.x);
                    CAPTURE(first);
                    CAPTURE(second);
                    CAPTURE(offset);
                    CAPTURE(i);
                    REQUIRE(mesh.covered(p, Material::Asphalt));
                    const float height = mesh.top;
                    if (i > 0) CHECK(std::abs(height - previous) < 0.012f);
                    CHECK_FALSE((mesh.covered(p, Material::Paving) && mesh.top > height));
                    previous = height;
                }
            }
        }
    }
    const auto lanes = traffic::buildLanes(mesh.plan);
    int turns = 0;
    for (const auto& lane : lanes.lanes) {
        if (!lane.link || glm::distance(lanes.nodes[std::size_t(lane.node)].pos, node) > 0.01) continue;
        ++turns;
        for (double s = 0; s <= lane.length(); s += 0.25) {
            const auto d = lane.dir(s);
            for (const double offset : {-0.9, 0.9}) {
                const auto p = lane.point(s) + offset * glm::dvec2(-d.y, d.x);
                CAPTURE(p.x);
                CAPTURE(p.y);
                REQUIRE(mesh.covered(p, Material::Asphalt));
                const float height = mesh.top;
                CHECK_FALSE((mesh.covered(p, Material::Paving) && mesh.top > height));
            }
        }
    }
    CHECK(turns == 6);
}

TEST_CASE("highway: adjacent exits share the run between two diamonds without crossing") {
    terrain::Island land(42);
    land.setGroundProfile([](std::uint64_t, glm::dvec2) { return 20.; });
    RoadNet net;
    net.roads.push_back({RoadKind::Highway,kHighwayWidth,0.,-1,false,
                         {{-710,0},{-235,0},{235,0},{710,0}}});
    for (double x : {-235.,235.})
        net.roads.push_back({RoadKind::Arterial,10.,0.,-1,false,{{x,-320},{x,0},{x,320}}});
    addInterchanges(net,land);
    REQUIRE(net.viaducts.size()==2);
    REQUIRE(net.roads.size()==11);
    for (std::size_t i=3;i<7;++i) for (std::size_t j=7;j<11;++j) {
        const auto& a=net.roads[i].pts;
        const auto& b=net.roads[j].pts;
        for(std::size_t k=1;k<a.size();++k) for(std::size_t l=1;l<b.size();++l)
            REQUIRE_FALSE(segmentCross(a[k-1],a[k],b[l-1],b[l]));
    }
}
