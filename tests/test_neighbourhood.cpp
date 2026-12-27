#include "plan.hpp"
#include "road_components.hpp"
#include "shared_plan.hpp"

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
