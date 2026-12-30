#include "plan.hpp"
#include "hood_lookup.hpp"
#include "road_components.hpp"
#include "shared_plan.hpp"
#include "gen/cell.hpp"
#include "gen/interior.hpp"
#include "historic_quarter.hpp"
#include "mesh_checks.hpp"

#include <doctest.h>

#include <cmath>

using namespace town;

TEST_CASE("neighbourhoods: downtown first, apart, on dry gentle land, 15° frames") {
    for (std::uint64_t seed : {42ull, 7ull}) {
        CAPTURE(seed);
                                                                              
        const terrain::Island island(seed);
        const std::vector<Neighbourhood> hoods = placeNeighbourhoods(island), again = placeNeighbourhoods(island);
        REQUIRE(hoods.size() == again.size());
        CHECK(hoods.size() >= 5);
        CHECK(hoods[0].zone == grid::Zone::Downtown);
        CHECK(hoods[0].centre == grid::kTownCentre);
        int residential = 0, suburbs = 0;
        for (std::size_t i = 0; i < hoods.size(); ++i) {
            CHECK(hoods[i].centre == again[i].centre);
            CHECK(hoods[i].zone != grid::Zone::Rural);
            residential += hoods[i].zone == grid::Zone::Residential;
            const double steps = hoods[i].angle / (3.14159265358979323846 / 12.0);
            CHECK(std::abs(steps - std::round(steps)) < 1e-9);
            if (i == 0) continue;
            if (hoods[i].suburb) {                                                            
                ++suburbs;
                CHECK(hoods[i].zone == grid::Zone::Residential);
                CHECK(island.shore(hoods[i].centre) > 200.0);
                CHECK(regionAt(island, hoods, hoods[i].centre).hood == int(i));
                const double out = glm::length(hoods[i].centre - grid::kTownCentre);
                CHECK(out > kRingMinRadius + kPastRing);
                CHECK(out < kRingMaxRadius + kPastRing + kSuburbOut + 1.0);
                for (std::size_t j = 0; j < i; ++j)
                    if (hoods[j].suburb) CHECK(glm::length(hoods[i].centre - hoods[j].centre) >= kSuburbSpacing);
                continue;
            }
            CHECK(!suburbs);                      
            CHECK(island.shore(hoods[i].centre) > 300.0);
            for (std::size_t j = 0; j < i; ++j)
                CHECK(glm::length(hoods[i].centre - hoods[j].centre) >= (j == 0 ? kDowntownSpacing : kHoodSpacing));
        }
        CHECK(residential >= 2);
        CHECK(suburbs >= 2);
    }
}

TEST_CASE("regions: centres own themselves, borders and the beach are green") {
    const town::Plan& plan = plan42();
    const auto& hoods = plan.hoods();
    for (std::size_t i = 0; i < hoods.size(); ++i) {
        const auto point = hoods[i].centre + glm::dvec2(20.0, 10.0);
        const Region boundary = hoodAt(plan.island(), hoods, point);
        const Region r = plan.region(point);
        CAPTURE(i);
        CHECK(boundary.hood == int(i));
        CHECK_FALSE(boundary.green);
        CHECK(r.hood == boundary.hood);
        CHECK(r.green == (slopeAt(plan.island(), point) > kMaxBuildSlope));
    }
    CHECK(plan.zoneAt(grid::kTownCentre) == grid::Zone::Downtown);
                                                                             
    const glm::dvec2 beach = plan.island().beachDir();
    bool green = false;
    for (double d = 0.0; plan.island().shore(beach * d) > 0.0; d += 4.0)
        green = green || plan.region(beach * d).green;
    CHECK(green);
                                                                      
    const glm::dvec2 mid = (hoods[0].centre + hoods[1].centre) * 0.5;
    const Region r = hoodAt(plan.island(), hoods, mid);
    CHECK((r.green || r.hood < 0));
                                                                  
    CHECK(plan.zoneAt({7000.0, 7000.0}) == grid::Zone::Rural);
}

TEST_CASE("neighbourhood lookup preserves the exact owner and green belts along farm approaches") {
    const auto& plan=plan42();
    const auto& land=plan.island();
    const auto check=[&](const std::vector<Neighbourhood>& hoods) {
        const HoodLookup index(land,hoods);
        const auto verify=[&](glm::dvec2 p) {
            const auto full=hoodAt(land,hoods,p);
            CHECK(index.owner(p)==full.hood);
            CHECK(index.owner(p,false)==(full.green ? -1 : full.hood));
        };
        for (const auto& hood:hoods) {
            verify(hood.centre);
            for (double t:{-.45,.85,1.,1.24,2.1}) {
                verify(hood.centre+t*hood.reach*hood.u());
                verify(hood.centre-t*hood.reach*hood.v());
            }
        }
        for (int i=-12;i<=12;++i) for (int j=-12;j<=12;++j)
            verify({i*512.,j*512.});
    };
    check(plan.hoods());
    // Overlapping suburbs, ordinary districts and a pair of equidistant
    // centres stress ties, reach clipping and negative bin boundaries.
    auto sample=std::vector<Neighbourhood>(24);
    for (int i=0;i<24;++i) {
        sample[i].centre={(i%6-3)*384.,(i/6-2)*512.};
        sample[i].reach=i%4 ? 380. : 690.;
        sample[i].suburb=i%5==1;
    }
    check(sample);
}

TEST_CASE("farms: nearest site owns a point, field grid round the farmyard") {
    const town::Plan& plan = plan42();
    for (const glm::dvec2 p : {glm::dvec2(-1144.0, 1416.0), glm::dvec2(2500.0, -900.0), glm::dvec2(-30.0, 4000.0)}) {
        const Farm f = plan.farmAt(p);
        CHECK(f == plan.farmAt(p));
        for (int j = f.j - 1; j <= f.j + 1; ++j)
            for (int i = f.i - 1; i <= f.i + 1; ++i)
                CHECK(glm::length(p - f.site) <= glm::length(p - farm(plan.seed(), i, j).site) + 1e-9);
        CHECK(f.fieldOf(f.site) == glm::ivec2(0));
        CHECK(cropOf(f, {0, 0}) == Crop::Pasture);
        const glm::dvec2 l = f.local(f.pos(2.0, -1.0));
        CHECK(l.x == doctest::Approx(2.0));
        CHECK(l.y == doctest::Approx(-1.0));
        CHECK(cropOf(f, {3, 2}) == cropOf(farm(plan.seed(), f.i, f.j), {3, 2}));
    }
                                                                                 
    CHECK_FALSE(plan.farmland(grid::kTownCentre));
    CHECK_FALSE(plan.farmland({7000.0, 7000.0}));
    int farmland = 0;
    for (double z = -3000.0; z <= 3000.0; z += 250.0)
        for (double x = -3000.0; x <= 3000.0; x += 250.0) farmland += plan.farmland({x, z});
    CHECK(farmland > 20);
}

TEST_CASE("beach villages and street connections on seed 42") {
    const auto& plan=plan42();
    const auto& net=plan.roads();
    struct Sample {
        double belt;
        int villages=0, linked=0, ends=0, blind=0, circles=0;
    };
    Sample stats[]={{600.},{1000.},{1500.}};
    const auto count=[&](const Road& r) {
        if (r.hood<0 || r.pts.size()<2) return;
        for (const auto p:{r.pts.front(),r.pts.back()}) {
            const double coast=plan.island().shore(p);
            if (coast>stats[2].belt) continue;
            // Count real ends, including those without a marked turning circle.
            const auto view=plan.roadsNear(p-15.,p+15.);
            const bool joined=std::any_of(view.roads.begin(),view.roads.end(),[&](const auto& ref){
                const auto& other=*ref.road;
                if (&r==&other || other.pts==r.pts) return false;
                for (std::size_t k=1; k<other.pts.size(); ++k)
                    if (segmentDistance(p,other.pts[k-1],other.pts[k])<other.width*.5) return true;
                return false;
            });
            for (auto& sample:stats) if (coast<=sample.belt) {
                ++sample.ends;
                sample.blind+=!joined;
                sample.circles+=r.deadEnd && p==r.pts.back();
            }
        }
    };
    std::vector<bool> linked(plan.towns().size());
    for (std::size_t i=0; i<net.roads.size(); ++i) {
        const auto& r=net.roads[i];
        if (r.town>=0 && plan.roadHasAccess(i)) linked[std::size_t(r.town)]=true;
        count(r);
    }
    int seaside=0, homes=0;
    for (std::size_t i=0; i<plan.towns().size(); ++i) {
        const auto& t=plan.towns()[i];
        if (!t.village) continue;
        const double coast=plan.island().shore(t.centre);
        for (auto& sample:stats) if (coast<=sample.belt) {
            ++sample.villages;
            sample.linked+=linked[i];
        }
        if (!t.continental || coast>stats[2].belt+500.) continue;
        const auto tile=plan.layout(layoutAt(t.centre));
        REQUIRE(tile);
        for (const auto& r:tile->streets.roads) count(r);
        if (!plan.hoods()[t.firstHood].seaside) continue;
        CAPTURE(t.centre.x);
        CAPTURE(t.centre.y);
        ++seaside;
        CHECK(linked[i]);
        CHECK(coast<=525.);
        CHECK_FALSE(tile->plots.empty());
        homes+=int(tile->plots.size());
        RoadComponents network(tile->streets);
        const auto entry=network.rootAt(t.villageEntry);
        REQUIRE(entry);
        for (std::size_t j=0; j<tile->streets.roads.size(); ++j) {
            const auto& road=tile->streets.roads[j];
            if (road.hood<0) continue;
            CHECK(network.root(j)==*entry);
            CHECK_FALSE(road.deadEnd);
            for (const auto p:road.pts) {
                CHECK(plan.island().shore(p)>kBeachBelt);
                CHECK_FALSE(plan.waterReserved(p));
            }
        }
    }
    MESSAGE(seaside << " beach villages with " << homes << " plots");
    for (const auto& s:stats)
        MESSAGE("beach " << s.belt << " m: " << s.villages << " villages (" << s.linked << " linked), "
                << s.blind << " blind out of " << s.ends << " ends, " << s.circles << " turning circles");
    // Before closing the short streets seed 42 had 537 unconnected ends
    // and 25 villages in the first kilometre. Keep some quiet lanes, too.
    CHECK(seaside>=6);
    CHECK(stats[1].villages>=31);
    CHECK(stats[1].linked==stats[1].villages);
    CHECK(stats[1].blind>=390);
    CHECK(stats[1].blind<=465);
}

TEST_CASE("historic: the core is continuous, outskirts taper, and the old Mediterranean quarter stays distinct") {
    Neighbourhood hood;
    hood.centre = {42,73};
    hood.reach = 280.;
    CHECK(stoneCoverage(hood,hood.centre) == 0.f);
    hood.oldTown = true;
    CHECK(stoneCoverage(hood,hood.centre) == 1.f);
    const auto at = [&](double r) { return hood.centre + glm::dvec2(r * hood.reach,0.); };
    CHECK(stoneCoverage(hood,at(.2)) == 1.f);
    CHECK(stoneCoverage(hood,at(.61)) > stoneCoverage(hood,at(.84)));
    CHECK(stoneCoverage(hood,at(.86)) > 0.f);
    CHECK(stoneCoverage(hood,at(1.)) == 0.f);
    hood.mediterranean = true;
    CHECK(stoneCoverage(hood,hood.centre) == 0.f);
    int satellite = 0;
    for (int seed = 0; seed<100; ++seed) {
        std::vector<glm::ivec2> blocks;
        for (int x=0; x<4; ++x) for (int z=0; z<4; ++z) {
            if (historicBlocks(seed,true,x,z)) blocks.emplace_back(x,z);
            if (historicBlocks(seed,false,x,z)) ++satellite;
        }
        REQUIRE(blocks.size() == 2);
        const auto d = glm::abs(blocks.front()-blocks.back());
        CHECK(d.x+d.y == 1);
    }
    CHECK(satellite > 3);
    CHECK(satellite < 35);
}

TEST_CASE("historic: house geometry shares party walls, rooms, entrances and roof profile at every detail") {
    using namespace gen;
    for (auto style : {StoneHouse::Limestone, StoneHouse::Brownstone})
        for (unsigned seed : {1u,2u,3u,5u,9u,18u}) {
            CAPTURE(seed);
            CAPTURE(style);
            Placement p;
            p.stone = style;
            p.partyWalls = 1u << 1;
            p.type = BuildingType::Loft;
            p.lot = {{-5.8f,-7.f},{5.8f,7.f}};
            p.seed = seed;
            const auto model = p.model();
            p.footprint = footprintOf(model);
            CHECK(p.footprint.size().x == p.lot.size().x);
            auto interior = interiorPlan(p, {});
            REQUIRE(interior);
            REQUIRE(interior->stairs);
            CHECK(interior->use == InteriorUse::House);
            CHECK(interior->partyWalls == 1u << 1);
            CHECK(interior->floors.size() >= 3);
            CHECK(interior->door.z == doctest::Approx(p.footprint.max.y));
            const auto& f = model.office.facade;
            const auto bays = repeatAlong(p.footprint.size().y - 2*f.corner,f.bay);
            const auto z = p.footprint.min.y + f.corner + bays.centre(0);
            CHECK_FALSE(interior->breakWindow(interior->world({p.footprint.max.x,1.3f,-z})));
            CHECK(interior->breakWindow(interior->world({p.footprint.min.x,1.3f,z})));
            std::size_t last = 0;
            float peak = 0.f;
            for (int lod : {0,1,2}) {
                CAPTURE(lod);
                std::vector<Vertex> v;
                MeshBuilder m(v);
                generateBuilding(m,model,lod);
                mesh_checks::checkValid(v);
                CHECK((!lod || last > v.size()));
                last = v.size();
                float top = 0.f;
                int tagged = 0, left = 0, right = 0, lamps = 0;
                for (const auto& vert : v) {
                    if ((vert.windowId >> 24) == 0x5Au) ++tagged;
                    if (vert.material == unsigned(Material::Lamp)) ++lamps;
                    if (vert.material == unsigned(Material::Glass)) {
                        if (vert.normal.x > .99f && vert.pos.x > p.footprint.max.x-.25f) ++right;
                        if (vert.normal.x < -.99f && vert.pos.x < p.footprint.min.x+.25f) ++left;
                    }
                    top = std::max(top,vert.pos.y);
                }
                CHECK(right == 0);
                if (lod < 2) {
                    CHECK(tagged > 0);
                    CHECK(left > 0);
                    CHECK(lamps > 0);
                }
                if (!lod) peak = top;
                CHECK(std::abs(top - peak) < .6f);
            }
        }
}

TEST_CASE("historic: the live city has multiple rows of individually enterable attached homes") {
    const auto& plan = plan42();
    struct Home { glm::dvec2 front, left, right; unsigned partyWalls; };
    std::vector<Home> homes;
    int pairs = 0;
    for (const auto& city : plan.metro().metros()) {
        const auto tile = plan.layout(layoutAt(city.centre));
        if (!tile) continue;
        std::vector<grid::CellCoord> cells;
        for (const auto& plot : tile->plots) {
            if (plot.hood <= 0 || !stoneCoverage(tile->hoods[plot.hood],plot.centre)) continue;
            const auto cell = grid::cellAt(plot.centre.x,plot.centre.y);
            if (std::find(cells.begin(),cells.end(),cell) == cells.end()) cells.push_back(cell);
        }
        for (const auto cell : cells) {
            const auto origin = grid::cellOrigin(cell);
            for (const auto& p : gen::planCell(plan,cell)) {
                if (p.stone == gen::StoneHouse::None) continue;
                const auto interior = gen::interiorPlan(p,origin);
                REQUIRE(interior);
                const bool shop=p.model().office.shops;
                REQUIRE(interior->use == (shop ? gen::InteriorUse::Shop : gen::InteriorUse::House));
                if (shop) REQUIRE(interior->floors.size()>1);
                if (shop) CHECK(interior->floors.front().facade.ground.arch);
                const auto& box = p.footprint;
                const glm::dvec2 f(p.forward), r(f.y,-f.x);
                const auto face = origin+glm::dvec2(p.centre)+f*double(box.max.y);
                const Home a{f,face+r*double(box.min.x),face+r*double(box.max.x),p.partyWalls};
                for (const auto& b : homes) {
                    if (glm::dot(a.front,b.front) < .9999) continue;
                    const bool left = glm::distance(a.left,b.right) < .001;
                    if (!left && glm::distance(b.left,a.right) >= .001) continue;
                    CHECK((a.partyWalls & (1u << (left ? 3 : 1))) != 0);
                    CHECK((b.partyWalls & (1u << (left ? 1 : 3))) != 0);
                    ++pairs;
                }
                homes.push_back(a);
            }
        }
        if (pairs >= 4) break;
    }
    MESSAGE("stone homes ", homes.size(), ", attached pairs ", pairs);
    CHECK(homes.size() >= 10);
    CHECK(pairs >= 4);
}

TEST_CASE("a town collector stops on the near bank before a highway can snap to its tip") {
    terrain::Island land(42);
    land.setGroundProfile([](std::uint64_t, glm::dvec2) { return 12.; });
    std::vector<Neighbourhood> hoods(2);
    hoods[0].centre = {3000., 0.};
    hoods[1].zone = grid::Zone::Office;
    std::optional<SquareSite> square;
    const auto dry = buildStreets(land, hoods, 1, square);
    REQUIRE_FALSE(dry.empty());
    const auto& road = dry.front();
    REQUIRE(road.kind == RoadKind::Collector);
    REQUIRE(road.pts.back().x > 150.);
    // The channel is narrower than one 16 m growth step.
    land.setWatershed(terrain::Watershed({{1, {{115., -600.}, 12., 3.}, {{115., 600.}, 11., 3.}}}));
    square.reset();
    const auto streets = buildStreets(land, hoods, 1, square);
    REQUIRE_FALSE(streets.empty());
    const auto& collector = streets.front();
    CHECK(collector.pts.back().x > 72.);
    CHECK(collector.pts.back().x + collector.halfCorridor() <= 112.);
}

TEST_CASE("street grid surveys each shared edge midpoint only once") {
    static thread_local std::vector<glm::dvec2> probes;
    probes.clear();
    terrain::Island land(42);
    land.setPlanet();
    land.setGroundProfile([](std::uint64_t,glm::dvec2 p){ probes.push_back(p); return 10.; });
    std::vector<Neighbourhood> hoods(1);
    hoods[0].centre={-144495.,11430.};
    hoods[0].avenue=true;
    std::optional<SquareSite> square;
    const auto roads=buildStreets(land,hoods,0,square,26);
    int edges=0;
    for (const auto& road:roads) for (std::size_t k=1;k<road.pts.size();++k) {
        const auto middle=(road.pts[k]+road.pts[k-1])*.5;
        CHECK(std::count(probes.begin(),probes.end(),middle)==1);
        ++edges;
    }
    CHECK(edges>20);
}
