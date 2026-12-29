#include "gen/river_surface.hpp"
#include "gen/pond_surface.hpp"
#include "gen/trails.hpp"
#include "terrain.hpp"
#include "roads.hpp"
#include "gen/colliders.hpp"
#include "player.hpp"
#include "shared_plan.hpp"
#include "pond_drives.hpp"
#include "stream_survey.hpp"
#include "vehicle.hpp"
#include "watershed.hpp"
#include <doctest.h>
#include <cmath>
#include <map>
#include <unordered_set>

TEST_CASE("watershed connects tributaries to independent coastal outlets") {
    for (const auto seed : {42u, 43u}) {
        CAPTURE(seed);
        terrain::Island land(seed);
        land.placeMassif();
        auto water = terrain::buildWatershed(land);
        const auto again = terrain::buildWatershed(land);
        const auto reaches = water.reaches();
        REQUIRE(reaches.size() > 25);
        REQUIRE(again.reaches().size() == reaches.size());
        CHECK(reaches.front().from.surface > 60.0);
        using Position = std::pair<double, double>;
        const auto key = [](glm::dvec2 p) { return Position{p.x, p.y}; };
        std::map<Position, const terrain::RiverReach*> outgoing;
        std::map<Position, std::size_t> incoming;
        std::map<Position, int> mainStem;
        int contractions = 0;
        std::unordered_set<std::uint64_t> ids;
        for (std::size_t i = 0; i < reaches.size(); ++i) {
            const auto& r = reaches[i];
            CHECK(ids.insert(r.id).second);
            CHECK(outgoing.emplace(key(r.from.position), &r).second);
            ++incoming[key(r.to.position)];
            CHECK(r.id == again.reaches()[i].id);
            CHECK(r.from.position == again.reaches()[i].from.position);
            CHECK(r.to.position == again.reaches()[i].to.position);
            CHECK(r.to.surface < r.from.surface);
            const double length = glm::distance(r.from.position, r.to.position);
            CHECK(std::abs(r.from.halfWidth / r.to.halfWidth - 1.) <= .0000231 * length);
            contractions += r.to.halfWidth < r.from.halfWidth;
        }
        std::size_t outlets = 0, junctions = 0;
        for (const auto& r : reaches) {
            const auto next = outgoing.find(key(r.to.position));
            if (next == outgoing.end()) {
                CHECK(land.shore(r.to.position) < 0.0);
                CHECK(r.to.surface == 0.0);
                ++outlets;
                continue;
            }
            CHECK(r.to.surface == next->second->from.surface);
            if (r.to.halfWidth == next->second->from.halfWidth) ++mainStem[next->first];
            else {
                CHECK(incoming[next->first] > 1);
                CHECK(r.to.halfWidth <= 20.);
                CHECK(r.to.halfWidth <= .40 * next->second->from.halfWidth);
            }
        }
        for (const auto& [p, count] : incoming) {
            if (count < 2) continue;
            CHECK(outgoing.contains(p));
            CHECK(mainStem[p] == 1);
            ++junctions;
        }
        MESSAGE("Coastal rivers " << outlets << ", confluences " << junctions);
        CHECK(contractions > 20);
        CHECK(outlets >= 16);
        CHECK(junctions >= 12);
        CHECK(std::count_if(reaches.begin(), reaches.end(), [](const auto& r) {
            return r.to.surface == 0 && r.to.halfWidth >= 100;
        }) >= 3);
        const auto r = reaches[reaches.size() / 2];
        land.setWatershed(std::move(water));
        const auto mid = glm::mix(r.from.position, r.to.position, 0.5);
        REQUIRE(land.nearRiver(mid));
        CHECK(land.ground(mid) < glm::mix(r.from.surface, r.to.surface, 0.5));
    }
}

TEST_CASE("seed 42 main river ends at the first coastal inlet") {
    const auto& land = plan42().island();
    const auto river = land.watershed().reaches();
    REQUIRE_FALSE(river.empty());
    double offshore = 0.0;
    bool enteredSea = false;
    for (const auto& reach : river) {
        const double length = glm::distance(reach.from.position, reach.to.position);
        const int steps = std::max(1, int(std::ceil(length / 4.0)));
        for (int k = 1; k <= steps; ++k) {
            const auto p = glm::mix(reach.from.position, reach.to.position, (double(k) - 0.5) / steps);
            enteredSea |= land.shore(p) < 0.0;
            if (enteredSea) offshore += length / steps;
        }
        if (reach.to.surface == 0.0) break;
    }
    CHECK(enteredSea);
    CHECK(offshore < 22.0);
}

TEST_CASE("river bed and surface match across a cell seam") {
    const terrain::Watershed channel({{12, {{200.0, 60.0}, 18.0, 7.0}, {{315.0, 60.0}, 17.0, 9.0}}});
    const auto across = glm::dvec2(256.0, 60.0);
    const auto before = channel.sample(across - glm::dvec2(0.001, 0.0));
    const auto after = channel.sample(across + glm::dvec2(0.001, 0.0));
    REQUIRE(before);
    REQUIRE(after);
    CHECK(before->id == after->id);
    CHECK(std::abs(before->surface - after->surface) < 0.001);
    CHECK(channel.shapeGround(across, 23.0) < before->surface);
    CHECK(channel.shapeGround(across + glm::dvec2(0.0, 150.0), 23.0) == 23.0);

    std::vector<Vertex> left, right;
    gen::addRiverSurface(left, channel, {0.0, 0.0}, 256.0, true);
    gen::addRiverSurface(right, channel, {256.0, 0.0}, 256.0);
    REQUIRE_FALSE(left.empty());
    REQUIRE_FALSE(right.empty());
    int shared = 0;
    for (const auto& a : left) {
        if (a.pos.x != 256.0f) continue;
        bool found = false;
        for (const auto& b : right) {
            if (b.pos.x != 0.0f) continue;
            if (a.pos.z == b.pos.z && a.pos.y == b.pos.y) found = true;
        }
        CHECK(found);
        shared += found;
    }
    CHECK(shared >= 2);
}

TEST_CASE("coarse river stays on the hydraulic profile including the rounded spring") {
    const terrain::Watershed channel({{12, {{45.0, 60.0}, 18.0, 7.0}, {{210.0, 60.0}, 17.0, 9.0}}});
    for (bool fine : {false,true}) {
        std::vector<Vertex> river;
        gen::addRiverSurface(river, channel, {0.0, 0.0}, 256.0, fine);
        REQUIRE_FALSE(river.empty());
        for (const auto& v : river)
            CHECK(v.pos.y == doctest::Approx(18.f - std::max(0.f,v.pos.x-45.f)/165.f));
        CHECK(std::any_of(river.begin(), river.end(), [](const auto& v) { return v.pos.x < 39.f; }));
        CHECK(std::any_of(river.begin(), river.end(), [](const auto& v) { return v.pos.x == 210.f; }));
    }
}

TEST_CASE("river bed depth tapers to zero at the same bank used by the water mesh") {
    const terrain::RiverPoint bend{{100, 100}, 18.0, 10.0};
    const terrain::Watershed channel({{1, {{20, 100}, 19.0, 9.0}, bend}, {2, bend, {{160, 155}, 17.0, 12.0}}});
    CHECK(channel.bankOffset(0, 1.0) == channel.bankOffset(1, 0.0));
    const auto& r = channel.reaches()[1];
    const double t = 0.5;
    const auto centre = glm::mix(r.from.position, r.to.position, t);
    const auto edge = channel.bankOffset(1, t);
    const double level = glm::mix(r.from.surface, r.to.surface, t);
    const auto bank = channel.sample(centre + edge);
    const auto deep = channel.sample(centre);
    REQUIRE(bank);
    REQUIRE(deep);
    CHECK(std::abs(bank->signedBankDistance) < 0.02);
    CHECK(bank->depth < 0.001);
    CHECK(deep->depth > 0.9);
    CHECK(channel.shapeGround(centre, 23.0) == doctest::Approx(level - deep->depth));
    CHECK(channel.shapeGround(centre + edge, 23.0) == doctest::Approx(level).epsilon(0.001));
    CHECK(channel.shapeGround(centre + 1.2 * edge, 23.0) > level);
}

TEST_CASE("an inland bridge uses dry approaches and leaves the channel open") {
    terrain::Island land(42);
    land.setGroundProfile([](std::uint64_t, glm::dvec2) { return 20.0; });
    land.setWatershed(terrain::Watershed({{91, {{0.0, -150.0}, 19.0, 8.0}, {{0.0, 150.0}, 18.9, 8.0}}}));
    town::RoadNet net;
    town::Road road;
    road.kind = town::RoadKind::Arterial;
    road.pts = {{-180.0, 0.0}, {180.0, 0.0}};
    net.roads.push_back(road);
    town::addRiverBridges(net, land);
    REQUIRE(net.viaducts.size() == 1);
    const auto& bridge = net.viaducts.front();
    CHECK(bridge.river);
    CHECK(bridge.piers.empty());
    CHECK(bridge.clearUnder(180.0));
    CHECK(town::surfaceHeight(land, net, 0, {0.0, 0.0}) > 18.95 + town::kDeckDepth + 3.1);
    CHECK_FALSE(land.reservesWater({bridge.a0 - 180.0, 0.0}));
    CHECK_FALSE(land.reservesWater({bridge.a1 - 180.0, 0.0}));
}

TEST_CASE("seed 42 bridge supports a player and car on the streamed collision deck") {
    const auto& plan = plan42();
    const auto& roads = plan.roads();
    const auto bridge = std::find_if(roads.viaducts.begin(), roads.viaducts.end(), [](const auto& v) { return v.river; });
    REQUIRE(bridge != roads.viaducts.end());
    const auto& road = roads.roads[bridge->road];
    const auto lane = [&](double s) -> glm::dvec2 {
        double arc = 0.0;
        for (std::size_t i = 1; i < road.pts.size(); ++i) {
            const auto a = road.pts[i - 1], b = road.pts[i];
            const double length = glm::distance(a, b);
            if (s <= arc + length && length > 0.0) {
                const auto d = (b - a) / length;
                return a + d * (s - arc) + glm::dvec2(d.y, -d.x) * (road.width * 0.25);
            }
            arc += length;
        }
        return road.pts.back();
    };
    const auto a = lane(bridge->a0 - 8.0), b = lane(bridge->a1 + 8.0);
    const auto lo = glm::min(a, b) - 30.0, hi = glm::max(a, b) + 30.0;
    const auto low = grid::cellAt(lo.x, lo.y), high = grid::cellAt(hi.x, hi.y);
    phys::World world;
    for (int z = low.z; z <= high.z; ++z)
        for (int x = low.x; x <= high.x; ++x) {
            CAPTURE(x);
            CAPTURE(z);
            const auto cell = gen::cellColliders(plan, {x, z});
            REQUIRE(std::all_of(cell.triangles.begin(), cell.triangles.end(), [](const auto& p) {
                return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z);
            }));
            CHECK(world.addStatic(cell).size() > cell.boxes.size());
        }
    world.step();

    const auto height = [&](glm::dvec2 p) { return town::surfaceHeight(plan.island(),roads,int(bridge->road),p); };
    const auto ground = [&](glm::dvec2 p) { return world.groundBelow(p.x, p.y, height(p) + 3.0, height(p) - 8.0); };
    for (double s = bridge->a0; s <= bridge->a1; s += 4.0) {
        const auto p = lane(s);
        const double expected = height(p);
        const auto hit = ground(p);
        if (const auto water = plan.island().watershed().sample(p); water && water->signedBankDistance<0.)
            CHECK(hit>water->surface+.6);
        if (std::abs(hit - expected) >= 0.18)
            MESSAGE("bridge lane at ", p.x, ", ", p.y, " expected ", expected, " island ", plan.island().ground(p),
                    " collision ", hit);
        CHECK(std::abs(hit - expected) < 0.18);
    }

    {
        phys::Player player(world, {a.x, ground(a) + 0.03, a.y});
        for (int i = 0; i < 4200 + int((bridge->a1-bridge->a0)*60.); ++i) {
            const auto p = player.position();
            const glm::dvec2 at(p.x, p.z);
            if (glm::distance(at, b) < 1.0) break;
            const double s = town::arcLength(road, at);
            const auto move = glm::normalize(lane(std::min(s + 2.5, bridge->a1 + 8.0)) - at);
            player.step({.move = glm::vec2(move), .walk = true}, phys::World::kStep);
            world.step();
        }
        CHECK(glm::distance(glm::dvec2(player.position().x, player.position().z), b) < 1.5);
        CHECK(player.onGround());
    }

    const auto departure = glm::normalize(lane(bridge->a0 - 2.0) - a);
    phys::Vehicle car(world, gen::carSpec(gen::Model::Sedan),
                      {float(a.x), float(ground(a) + 0.3), float(a.y)}, float(std::atan2(departure.x, departure.y)));
    for (int i = 0; i < 1200; ++i) {
        const auto p = car.position();
        const glm::dvec2 at(p.x, p.z);
        const double s = town::arcLength(road, at);
        if (s >= bridge->a1 + 4.0) break;
        const auto desired = glm::normalize(lane(s + 7.0) - at);
        const auto forward = car.body(1.0f)[2];
        const double delta = std::remainder(std::atan2(desired.x, desired.y) -
                                             std::atan2(double(forward.x), double(forward.z)), 6.283185307179586);
        const float steer = float(std::clamp(-1.6 * delta, -1.0, 1.0));
        car.drive({.throttle = car.forwardSpeed() < 7.0f ? 0.6f : 0.05f, .steer = steer}, phys::World::kStep);
        world.step();
        car.afterStep();
    }
    const auto end = car.position();
    CHECK(town::arcLength(road, {end.x, end.z}) >= bridge->a1 + 4.0);
    CHECK(car.wheelsOnGround() >= 2);
}

TEST_CASE("continental water stays below both banks after regional relief and drains to sea") {
    const auto& plan = plan42();
    const auto& land = plan.island();
    const auto& water = land.watershed();
    double lift = 0, cut = 0, maxFill = 0;
    int mouths = 0;
    glm::dvec2 worst{};
    for (std::size_t i = 0; i < water.reaches().size(); ++i) {
        const auto& r = water.reaches()[i];
        if (r.kind != terrain::Watercourse::River) continue;
        if (r.to.surface == 0.) {
            ++mouths;
            CHECK(land.shore(r.to.position)<0.);
        }
        for (double t : {0., .25, .5, .75}) {
            const auto mid = glm::mix(r.from.position, r.to.position, t);
            const auto height = glm::mix(r.from.surface, r.to.surface, t);
            cut = std::max(cut, land.height(mid)-height);
            for (double k : {-1., -.75, -.5, -.25, 0., .25, .5, .75, 1.}) {
                const auto p = mid + k * water.bankOffset(i,t);
                const double raw = land.height(p);
                if (raw < 1.) continue;
                if (height - raw > lift) { lift = height - raw; worst = mid; }
                maxFill = std::max(maxFill, water.shapeGround(p,raw)-raw);
            }
        }
    }
    MESSAGE("mouths ",mouths);
    MESSAGE("highest water over land ",lift," fill ",maxFill," max incision ",cut," location ",worst.x," ",worst.y);
    CHECK(mouths >= 16);
    CHECK(lift < .3);
    CHECK(maxFill == 0.);
    CHECK(cut < 85.);
}

TEST_CASE("a broad channel meets the bank continuously through the terrain grid") {
    const terrain::RiverPoint mid{{100.,0.},20.,120.};
    const terrain::Watershed water({{1,{{0.,0.},20.02,120.},mid},{2,mid,{{200.,0.},19.98,120.}}});
    const auto h=[&](double z){return water.shapeGround({50.,z}, 42.);};
    CHECK(h(120.)==doctest::Approx(20.01));
    CHECK(h(120.01)-h(119.99)<.01);
    CHECK(h(119.)<19.9);
    CHECK(h(121.)>20.04);
    CHECK(water.shapeGround({50.,120.}, 5.)==5.);
}

TEST_CASE("ponds along roads have real depth, bank clearance and clipped water meshes") {
    const auto& plan=plan42();
    const auto& land=plan.island();
    const auto& ponds=land.ponds();
    int urban=0,large=0,gardens=0;
    for (const auto& lake:ponds.all()) {
        const auto p=lake.centre;
        CAPTURE(p.x);
        CAPTURE(p.y);
        urban+=lake.urban;
        large+=lake.half.x>=80.;
        if (const auto* park=plan.metroPark(town::layoutAt(p))) {
            ++gardens;
            CHECK_FALSE(park->onPitch(p,lake.reach()));
            CHECK_FALSE(gen::onTrail(park,p,lake.reach()));
        }
        CHECK(ponds.at(p)==&lake);
        CHECK(plan.lakeDepth(p)==doctest::Approx(lake.depth));
        CHECK(land.groundBeforeRoadCuts(p)==doctest::Approx(lake.surface-lake.depth));
        CHECK(land.inlandWaterLevel(p)==lake.surface);
        CHECK_FALSE(plan.nearRail(p,lake.reach()));
        CHECK_FALSE(plan.onAirfield(p,lake.reach()));
        CHECK_FALSE(plan.onHarbour(p,lake.reach()));
        const auto dry=lake.edge({1.,0.})+lake.axis*3.;
        CHECK_FALSE(plan.waterReserved(dry));
        CHECK(plan.waterReserved(dry,5.));
        CHECK(land.groundBeforeRoadCuts(dry)>lake.surface);
        const auto origin=grid::cellOrigin(grid::cellAt(p.x,p.y));
        std::vector<Vertex> water;
        gen::addPondSurface(water,ponds,origin,grid::kCellSize);
        REQUIRE_FALSE(water.empty());
        const auto valid=[&](const Vertex& v) {
            return v.pos.x>=-.001f && v.pos.x<=grid::kCellSize+.001 &&
                   v.pos.z>=-.001f && v.pos.z<=grid::kCellSize+.001 &&
                   v.material==std::uint32_t(Material::LakeWater);
        };
        CHECK(std::all_of(water.begin(),water.end(),valid));
    }
    MESSAGE("seed 42 ponds=",ponds.all().size()," urban=",urban," park=",gardens,
            " semi-major axis >=80 m=",large);
    CHECK(urban>5);
    CHECK(gardens>0);
    CHECK(large>0);
}

TEST_CASE("ponds leave all permanent roads, tracks, plots and stops clear") {
    const auto& plan=plan42();
    const auto& ponds=plan.island().ponds();
    const auto clear=[&](glm::dvec2 a,glm::dvec2 b,double radius) {
        const int steps=std::max(1,int(std::ceil(glm::distance(a,b)/256.)));
        for (int i=0;i<steps;++i) {
            for (const auto j:ponds.near(glm::mix(a,b,(i+.5)/steps))) {
                const auto& lake=ponds.all()[j];
                if (town::segmentDistance(lake.centre,a,b)<radius+lake.reach()) return false;
            }
        }
        return true;
    };
    int conflicts=0;
    const auto& rail=plan.railway();
    for (std::size_t k=0;k<rail.pts.size();++k)
        conflicts+=!clear(rail.pts[k],rail.pts[rail.next(k)],town::kRailHalf);
    for (const auto& road:plan.roads().roads) for (std::size_t j=1;j<road.pts.size();++j)
        conflicts+=!clear(road.pts[j-1],road.pts[j],road.halfCorridor());
    for (const auto& t:plan.tracks()) for (std::size_t j=1;j<t.pts.size();++j)
        conflicts+=!clear(t.pts[j-1],t.pts[j],town::kTrackHalf);
    for (const auto& p:plan.plots()) conflicts+=!clear(p.centre,p.centre,glm::length(p.size)*.5);
    for (const auto& s:plan.stops()) conflicts+=!clear(s.centre,s.centre,50.);
    CHECK(conflicts==0);
}
TEST_CASE("lake islands have dry cottage pads and swimmable channels below ridges") { pond_drives::checkIslands(plan42()); }
TEST_CASE("woodland streams wind downhill to pools") { stream_survey::check(plan42()); }
TEST_CASE("ponds encountered while driving on the demo route") {
    pond_drives::checkBank(plan42());
    pond_drives::measure(plan42());
}
