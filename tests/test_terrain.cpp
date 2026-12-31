#include "grid.hpp"
#include "rng.hpp"
#include "sea.hpp"
#include "terrain.hpp"
#include "gen/vegetation.hpp"
#include "shared_plan.hpp"
#include "terrain_relief.hpp"
#include "terrain_outer.hpp"
#include "valley_approaches.hpp"
#include "urban_relief.hpp"

#include <doctest.h>

#include <algorithm>
#include <cmath>

using terrain::Island;

namespace {
constexpr std::uint64_t kSeeds[] = {1, 2, 3, 42, 1234567};
constexpr int kPlain = static_cast<int>(terrain::Landscape::Plain);

glm::dvec2 randomPoint(Rng& r, double half) {
    const double x = r.uniform(-1.f, 1.f) * half;
    return {x, r.uniform(-1.f, 1.f) * half};
}
}              

TEST_CASE("terrain: deterministic per seed, different between seeds") {
    const Island a(42), b(42), c(43);
    Rng r(7);
    int differs = 0;
    for (int i = 0; i < 200; ++i) {
        const glm::dvec2 p = randomPoint(r, 6000.0);
        CHECK(a.height(p) == b.height(p));
        differs += a.height(p) != c.height(p);
    }
    CHECK(differs > 150);
}

TEST_CASE("terrain: the coast closes inside the world") {
    for (const auto seed : kSeeds) {
        const Island island(seed);
        CAPTURE(seed);
        for (double t = -grid::kWorldHalf; t < grid::kWorldHalf; t += 64.0) {
            for (const double edge : {-grid::kWorldHalf + 200.0, grid::kWorldHalf - 200.0}) {
                CHECK(island.shore({t, edge}) < 0.0);
                CHECK(island.shore({edge, t}) < 0.0);
            }
        }
        CHECK(island.height(island.centre()) > 0.0);
        Rng r(seed);
        for (int i = 0; i < 300; ++i) {
            const terrain::Sample s = island.sample(randomPoint(r, grid::kWorldHalf));
            CHECK((s.height > 0.0) == (s.shore > 0.0));
        }
    }
}

TEST_CASE("terrain: town centre on a low plain behind a gentle beach") {
    for (const auto seed : kSeeds) {
        const Island island(seed);
        CAPTURE(seed);
        const terrain::Sample town = island.sample(grid::kTownCentre);
        CHECK(town.weight[kPlain] > 0.9);
        CHECK(town.height > 0.0);
        CHECK(town.height < 15.0);
        const glm::dvec2 d = island.beachDir();
        CHECK(std::abs(island.shore(d * terrain::kBeachInland)) < 1.0);
        double prev = town.height;
        for (double m = 8.0; m <= terrain::kBeachInland; m += 8.0) {
            const double h = island.height(d * m);
            CHECK(std::abs(h - prev) < 0.8);                
            prev = h;
        }
        CHECK(island.height(d * (terrain::kBeachInland + 100.0)) < 0.0);
    }
}

TEST_CASE("terrain: low dry coast clears maximum swell and blends to the wet fringe") {
    double maxSwell = 0.0;
    for (const glm::vec4& wave : sea::swellTerms()) maxSwell += wave.w;
    REQUIRE(terrain::kCoastalClearance > maxSwell);
    for (const auto seed : kSeeds) {
        const Island island(seed);
        int raised = 0, undersea = 0;
        for (double d = 550.0; d < 650.0; d += 0.25) {
            const glm::dvec2 p = island.beachDir() * d;
            const double raw = island.height(p), ground = island.ground(p);
            if (raw <= 0.0 || raw >= terrain::kCoastalClearance) {
                CHECK(ground == raw);
                undersea += raw < 0.0;
            } else {
                CHECK(ground >= raw);
                CHECK(ground <= terrain::kCoastalClearance);
                if (raw >= terrain::kWetFringe) {
                    CHECK(ground == terrain::kCoastalClearance);
                    ++raised;
                }
            }
        }
        CHECK(raised > 0);
        CHECK(undersea > 0);
    }
}

TEST_CASE("terrain: mountains with cliffs exist on every island") {
    for (const auto seed : kSeeds) {
        const Island island(seed);
        CAPTURE(seed);
        double top = 0.0, steepest = 0.0;
        const glm::dvec2 a = island.ridgeA(), b = island.ridgeB();
        for (int i = 0; i <= 400; ++i) {
            const glm::dvec2 p = glm::mix(a, b, i / 400.0);
            const double h = island.height(p);
            top = std::max(top, h);
            for (int k = 0; k < 60; ++k) {                             
                const glm::dvec2 q = p + glm::dvec2(b.y - a.y, a.x - b.x) * (k * 0.005);
                steepest = std::max(steepest, std::abs(island.height(q + glm::dvec2(2, 0)) -
                                                       island.height(q)) / 2.0);
            }
        }
        CHECK(top > 200.0);
        CHECK(steepest > 1.0);                                    
    }
}

TEST_CASE("terrain: continuous everywhere, including landscape borders") {
    for (const auto seed : kSeeds) {
        const Island island(seed);
        CAPTURE(seed);
        Rng r(seed + 99);
        int borders = 0;
        for (int i = 0; i < 4000; ++i) {
            const glm::dvec2 p = randomPoint(r, 5000.0);
            const terrain::Sample s = island.sample(p);
            const double mixed = 1.0 - *std::max_element(s.weight.begin(), s.weight.end());
            borders += mixed > 0.25;
            for (const glm::dvec2 step : {glm::dvec2(0.01, 0.0), glm::dvec2(0.0, 0.01)})
                CHECK(std::abs(island.height(p + step) - s.height) < 0.1);               
        }
        CHECK(borders > 50);                                           
    }
}

TEST_CASE("seed 42 coastal highlands have foothills on the strait") {
    Island land(42);
    land.placeMassif();
    const auto& massif = land.massif();
    REQUIRE(massif.placed);
    CHECK(land.height(massif.summit) > 2400.0);

    for (const auto coast : {glm::dvec2(-47850, -6298), glm::dvec2(-51231, -7565), glm::dvec2(-44871, -10391)}) {
        double low = land.height(coast), high = low;
        for (int z = -200; z <= 200; z += 10)
            for (int x = -200; x <= 200; x += 10) {
                const auto p = coast + glm::dvec2(x, z);
                const double height = land.height(p);
                low = std::min(low, height);
                high = std::max(high, height);
                for (const auto d : {glm::dvec2(10.0, 0.0), glm::dvec2(0.0, 10.0)})
                    CHECK(std::abs(height - land.height(p + d)) < 22.0);
            }
        CHECK(low < 0.0);
        CHECK(high > 25.0);
    }
}

TEST_CASE("seed 42 continental overlap joins inland hills across the old coast") {
    Island land(42);
    land.extendMainland();
    terrain::ReliefMask relief;
    relief.protect({-1000, -1000}, {1000, 1000});
    land.setReliefMask(std::move(relief));
    for (const auto seam : {glm::dvec2(-61720, 35984), glm::dvec2(-60824, 36384), glm::dvec2(-37912, 38304)}) {
        double minimum = land.height(seam);
        for (int z = -200; z <= 200; z += 10)
            for (int x = -200; x <= 200; x += 10) {
                const auto p = seam + glm::dvec2(x, z);
                const double height = land.height(p);
                minimum = std::min(minimum, height);
                REQUIRE(land.shore(p) > 4000.0);
                for (const auto d : {glm::dvec2(10.0, 0.0), glm::dvec2(0.0, 10.0)})
                    CHECK(std::abs(height - land.height(p + d)) < 22.0);
            }
        CHECK(minimum > 100.0);
    }
}

TEST_CASE("terrain: the mainland behind the town's island, ten times as wide, fused to it") {
    for (const auto seed : kSeeds) {
        const Island island(seed);
        CAPTURE(seed);
        const glm::dvec2 mid = island.mainCentre();
        const double far = glm::length(mid);
        for (double d = 400.0; d < far; d += 100.0) CHECK(island.shore(mid * (d / far)) > 0.0);
        double across = 0.0, top = 0.0;
        for (int a = 0; a < 16; ++a) {
            const glm::dvec2 dir(std::cos(a * 0.3927), std::sin(a * 0.3927));
            double reach = 0.0;
            for (double d = 0.0; d < 80000.0; d += 250.0) {
                const glm::dvec2 p = mid + dir * d;
                if (island.mainShore(p) > 0.0) reach = d;
                if (d < 40000.0 && int(d) % 1000 == 0) top = std::max(top, island.height(p));
            }
            across = std::max(across, reach);
        }
        MESSAGE("mainland reach " << across << " m, top " << top << " m");
        CHECK(across > 22000.0);
        CHECK(top > 700.0);
        CHECK(island.mainShore(grid::kTownCentre) < -3000.0);
        CHECK(island.shore(island.beachDir() * 1500.0) < 0.0);
    }
}

TEST_CASE("terrain: the plain rolls into rounded hills away from the town, and stays flat round it") {
    const terrain::Island island(42);
    double nearLo = 1e9, nearHi = -1e9, farHi = 0.0;
    int plain = 0;
    for (double z = -20000.0; z <= 20000.0; z += 150.0)
        for (double x = -20000.0; x <= 20000.0; x += 150.0) {
            const glm::dvec2 p(x, z);
            const terrain::Sample s = island.sample(p);
            if (s.shore < 600.0 || s.weight[0] < 0.95) continue;
            if (glm::length(p) < 1500.0) nearLo = std::min(nearLo, s.height), nearHi = std::max(nearHi, s.height);
            if (glm::length(p) > terrain::kPlainHillsFrom + 2000.0) farHi = std::max(farHi, s.height), ++plain;
        }
    MESSAGE("plain near the town " << nearLo << "-" << nearHi << " m, far plain up to " << farHi << " m (" << plain << " samples)");
    CHECK(plain > 1000);
    CHECK(nearHi - nearLo < 12.0);
    CHECK(farHi > 30.0);
}

TEST_CASE("mainland massif: dry approach, seeded relief and continuous foothills") {
    Island land(42), same(42), other(43);
    land.placeMassif();
    same.placeMassif();
    other.placeMassif();
    const auto& mountain = land.massif();
    REQUIRE(mountain.placed);
    REQUIRE(other.massif().placed);
    CHECK(mountain.summit == same.massif().summit);
    CHECK(mountain.summit != other.massif().summit);
    const double summit = land.ground(mountain.summit);
    const double valley = land.ground(mountain.valley);
    MESSAGE("summit (" << mountain.summit.x << ", " << mountain.summit.y << ") at " << summit
            << " m; valley (" << mountain.valley.x << ", " << mountain.valley.y << ") at " << valley << " m");
    CHECK(summit - valley >= 2000.0);
    CHECK(summit - valley <= 3000.0);
    CHECK(land.mainShore(mountain.summit) > terrain::Massif::kReach);
    CHECK(land.mainShore(mountain.valley) > 1800.0);
    CHECK(mountain.reserves(mountain.valley));
    CHECK(mountain.reserves(mountain.summit));
    CHECK_FALSE(mountain.reserves(grid::kTownCentre));
    CHECK(land.ground(mountain.summit) == same.ground(mountain.summit));

    const Island original(42);
    for (int i = 0; i < 32; ++i) {
        const double angle = i * 0.196349540849362;
        const glm::dvec2 direction(std::cos(angle), std::sin(angle));
        const auto edge = mountain.summit + direction * terrain::Massif::kReach;
        CHECK(land.shore(edge) > 0.0);
        CHECK(land.ground(edge) == doctest::Approx(original.ground(edge)));
        const auto inside = edge - direction * 0.1;
        CHECK(std::abs(land.ground(inside) - original.ground(inside)) < 0.001);
    }
}

TEST_CASE("mainland ridge has a saddle, unequal flanks, and a continuous foothill transition") {
    const auto h = [](double x, double z) {
        return terrain::ridgeHeight(42, {x, z}, {0.0, 0.0}, {9500.0, 0.0}, 1200.0, 2.0);
    };
    CHECK(h(5300.0, 0.0) > h(3610.0, 0.0) + 150.0);
    CHECK(h(5300.0, 1450.0) > h(5300.0, -1450.0) + 150.0);
    CHECK(h(5300.0, 4200.0) < 100.0);
    for (double z = -4500.0; z < 4500.0; z += 13.0) {
        CHECK(std::abs(h(5300.0, z) - h(5300.0, z + 0.01)) < 0.08);
    }
}

TEST_CASE("remote alpine folds have steep walls and gentle shoulders without height jumps") {
    const auto rise=[](glm::dvec2 p){ return terrain::outer::ranges(42,p,1.,.5); };
    int walls=0, shoulders=0;
    for (int j=-32;j<=32;++j) for (int i=-32;i<=32;++i) {
        const auto p=glm::dvec2(814000.,-465000.)+45.*glm::dvec2(i,j);
        const auto h=rise(p);
        const double grade=std::hypot(rise(p+glm::dvec2(45.,0.))-h,rise(p+glm::dvec2(0.,45.))-h)/45.;
        walls+=grade>.86;
        shoulders+=grade<.13;
        CHECK(std::abs(h-rise(p+glm::dvec2(.001,0.)))<.01);
    }
    CHECK(walls>600);
    CHECK(shoulders>100);
}

TEST_CASE("runoff cuts continuous branching channels into the upper massif") {
    terrain::Island land(42);
    land.placeMassif();
    const auto& m=land.massif();
    REQUIRE(m.incision.size()==std::size_t(m.kSamples*m.kSamples));
    int channels=0;
    for (float depth : m.incision) {
        REQUIRE(depth>=0.f);
        REQUIRE(depth<=92.f);
        channels+=depth>10.f;
    }
    CHECK(channels>500);
    CHECK(m.cutAt({0.,0.})==0.);
    CHECK(m.cutAt({m.kReach,0.})==0.);
    for (int k=-100; k<=100; ++k) {
        const double x=k*m.kPitch;
        CHECK(std::abs(m.cutAt({x-.001,420.})-m.cutAt({x+.001,420.})) < .01);
    }
}

TEST_CASE("exposed massif beds have local relief without steps at the lips of rifts") {
    terrain::Massif mountain;
    mountain.placed=true;
    int broken=0, gentle=0;
    for (double z=-1500.;z<1500.;z+=87.) {
        for (double x=-1250.;x<1250.;x+=59.) {
            const auto height=[&](double delta){ return mountain.rise(42,{x+delta,z}); };
            const auto h=height(0.);
            REQUIRE(std::isfinite(h));
            CHECK(std::abs(height(.001)-h)<.10);
            const auto bend=std::abs(height(-28.)+height(28.)-2.*h);
            broken+=bend>20.;
            gentle+=bend<8.;
        }
    }
    CHECK(broken>150);
    CHECK(gentle>100);
}

TEST_CASE("desert dunes form a gentle windward slope with a steeper slip face and fade at pads") {
    const auto face=terrain::desert::slipFace;
    CHECK(face(0.)==0.);
    CHECK(face(.73)==doctest::Approx(1.));
    CHECK(face(-.1)==doctest::Approx(face(.9)));
    CHECK(face(.73)-face(.87)>face(.73)-face(.59));
    const auto relief=terrain::desert::relief;
    double crest=0.;
    for (int i=0;i<2048;++i) {
        const glm::dvec2 p(3.1*i,2.9*i);
        const double lift=relief(42,p,1200.,52.,1.);
        crest=std::max(lift,crest);
        CHECK(lift>=0.);
        CHECK(relief(42,p,1200.,52.,0.)==0.);
        CHECK(relief(42,p,0.,52.,1.)==0.);
        CHECK(relief(42,p,1200.,52.,.5)==lift*.5);
    }
    CHECK(crest>15.);
}

TEST_CASE("desert cacti retain their silhouettes and fluted stems through both shrub detail levels") {
    for (auto species:{gen::Model::Cactus,gen::Model::BarrelCactus}) {
        const auto near=gen::plantMesh(species,0),far=gen::plantMesh(species,1);
        CHECK(gen::shrub(species));
        CHECK_FALSE(gen::smallProp(species));
        CHECK(far.size()<near.size());
        for (const auto* mesh:{&near,&far}) {
            float top=0,base=0,reach=0;
            for (const auto& v:*mesh) {
                top=std::max(top,v.pos.y);
                base=std::min(base,v.pos.y);
                reach=std::max(reach,glm::length(glm::vec2(v.pos.x,v.pos.z)));
                CHECK(glm::length(v.normal)==doctest::Approx(1.f));
            }
            CHECK(top>(species==gen::Model::Cactus ? 3.5f : .7f));
            CHECK(base<0.f);
            CHECK(reach>.5f);
        }
    }
}

TEST_CASE("desert spring-fed oases are clear of roads, swimmable and ringed by palms" * doctest::test_suite("full")) {
    const auto& plan=planOf(town::catalogue(42)[town::kDesertRegion]);
    const auto& land=plan.island();
    REQUIRE(land.desert());
    REQUIRE(land.ponds().all().size()>45);
    int deep=0,palms=0;
    for (const auto& lake:land.ponds().all()) {
        CHECK(land.lakeDepth(lake.centre)==doctest::Approx(lake.depth));
        CHECK(land.desertTint(lake.centre).g==1.f);
        CHECK(land.desertTint(lake.edge({1.,0.})+lake.axis*54.).g==0.f);
        CHECK_FALSE(plan.onAirfield(lake.centre,lake.reach()));
        deep+=lake.depth>=1.8;
    }
    const auto& lake=land.ponds().all().front();
    const auto at=grid::cellAt(lake.centre.x,lake.centre.y);
    for (int z=-1;z<=1;++z) for (int x=-1;x<=1;++x) {
        const auto plants=gen::plantCell(plan,{at.x+x,at.z+z},1);
        for (const auto& g:plants.groups)
            if (g.model>=gen::Model::PalmA && g.model<=gen::Model::PalmC) palms+=g.count;
    }
    MESSAGE(land.ponds().all().size()," oases, ",deep," deep pools, ",palms," palms at the first pool");
    CHECK(deep>40);
    CHECK(palms>=5);
}
