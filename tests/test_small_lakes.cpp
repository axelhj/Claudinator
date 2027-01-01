#include "gen/lake_surface.hpp"
#include "quarry.hpp"
#include "province_survey.hpp"
#include "shared_plan.hpp"
#include "gen/meadow.hpp"

#include <doctest.h>
#include <future>
#include <set>

TEST_CASE("regional tributary mouths remain open all the way into the receiving lake") {
    const town::Plan plan(town::province::startingWindow(town::planet(50)[0]));
    const auto& land=plan.island();
    int mouths=0,samples=0,dry=0;
    for (const auto& reach:land.watershed().reaches()) {
        const auto end=reach.to.position;
        const auto* lake=land.ponds().at(end,.01);
        if (!lake || lake->half.x<490. || std::abs(lake->bank(end))>.01) continue;
        ++mouths;
        const auto axis=glm::normalize(lake->centre-end);
        for (int i=1;i<=55;++i) {
            const auto p=end+axis*double(i);
            if (lake->bank(p)>-.5) continue;
            ++samples;
            dry+=land.ground(p)>=lake->surface;
        }
    }
    CAPTURE(mouths); CAPTURE(samples); CAPTURE(dry);
    REQUIRE(mouths>25);
    CHECK(samples>1000);
    CHECK(dry==0);
}

TEST_CASE("small lakes: a wet lowland survey includes tiny ponds and broader basins without a global list") {
    const auto& plan=planOf(town::planet(42).front());
    const auto& land=plan.island();
    const auto* field=land.ponds().field();
    REQUIRE(field);
    const auto before=land.ponds().all().size();
    int total=0,tiny=0,broad=0,wet=0,coast=0;
    std::set<std::uint64_t> unique;
    const auto patch=[](int x,int z) { return glm::dvec2(x*20480.,z*20480.); };
    for (int z=-15;z<=15;++z) for (int x=-16;x<=16;++x) {
        const auto origin=patch(x,z);
        const auto mid=origin+512.;
        if (land.shore(mid)<1200.) continue;
        ++coast;
        const int start=total;
        field->visit(land,origin,1024.,[&](const terrain::Pond& lake) {
            if (glm::any(glm::lessThan(lake.centre,origin)) || glm::any(glm::greaterThanEqual(lake.centre,origin+1024.))) return;
            ++total;
            if (lake.half.x<14.) ++tiny;
            if (lake.half.x>24.) ++broad;
            if (total%19) return;
            CHECK(land.ground(lake.centre)==doctest::Approx(double(lake.surface)-lake.depth));
            CHECK(land.lakeDepth(lake.centre)==doctest::Approx(lake.depth));
            CHECK(land.inlandWaterLevel(lake.centre).value_or(0.)==lake.surface);
            CHECK(plan.waterReserved(lake.centre));
            CHECK_FALSE(plan.onAirfield(lake.centre));
            CHECK_FALSE(plan.nearRail(lake.centre,lake.reach()));
            const auto c=grid::cellAt(lake.centre.x,lake.centre.y);
            unique.insert(grid::key(c));
            for (const auto& road:plan.roadsNear(c,85.).roads)
                for (std::size_t k=1;k<road.road->pts.size();++k) {
                    const auto& r=*road.road;
                    CHECK(town::segmentDistance(lake.centre,r.pts[k-1],r.pts[k])>=lake.reach()+r.halfCorridor());
                }
            const auto edge=lake.edge({1.,0.});
            CHECK(std::abs(land.ground(edge)-lake.surface)<.01);
            CHECK_FALSE(land.inlandWaterLevel(edge+lake.axis*1.));
        });
        if (total-start>=2) ++wet;
    }
    REQUIRE(coast>0);
    const double area=coast*1.024*1.024;
    MESSAGE(total << " ponds in " << area << " km2, " << total/area << " per km2, "
        << wet << " wet plots, " << tiny << " small and " << broad << " broad, bins " << field->bins());
    CHECK(total/area>2.);
    CHECK(total/area<10.);
    CHECK(tiny>total/8);
    CHECK(broad>total/25);
    CHECK(wet>coast/2);
    CHECK(unique.size()>20);
    CHECK(land.ponds().all().size()==before);
}

TEST_CASE("small lakes: a large hillside working excludes cached and new pond proposals") {
    auto land=planOf(town::planet(42).front()).island();
    const auto* field=land.ponds().field();
    REQUIRE(field);
    std::optional<terrain::Pond> pool;
    for (int i=1;i<200 && !pool;++i) {
        const auto origin=glm::dvec2(i*8192.,i*2048.);
        field->visit(land,origin,1024.,[&](const auto& lake){pool=lake;});
    }
    REQUIRE(pool);
    const auto p=pool->centre;
    REQUIRE(land.smallLake(p));
    const terrain::Quarry q{1,p,{0.,1.},610.,36.,pool->surface,4.,4,true};
    land.setQuarries(std::make_shared<const terrain::Quarries>(std::vector{q}));
    CHECK_FALSE(land.smallLake(p));
    CHECK_FALSE(land.smallLake(p,q.reach()));
    CHECK_FALSE(std::async(std::launch::async,[&]{return land.smallLake(p);}).get());
    land.setQuarries(nullptr);
    CHECK(land.smallLake(p));
}

TEST_CASE("small lakes: a repeated visit on another worker gives identical water and mesh") {
    const auto& plan=planOf(town::planet(42).front());
    const auto& land=plan.island();
    const auto* field=land.ponds().field();
    REQUIRE(field);
    std::optional<terrain::Pond> pool;
    for (int i=1;i<200 && !pool;++i) {
        const auto origin=glm::dvec2(i*8192.,i*2048.);
        field->visit(land,origin,1024.,[&](const auto& lake){pool=lake;});
    }
    REQUIRE(pool);
    const auto centre=pool->centre;
    const auto origin=grid::cellOrigin(grid::cellAt(centre.x,centre.y));
    const auto mesh=[&] {
        std::vector<Vertex> water;
        gen::addLakeSurface(water,plan,origin,grid::kCellSize);
        return water;
    };
    auto pending=std::async(std::launch::async,mesh);
    const auto a=mesh(),b=pending.get();
    REQUIRE(a.size()>=60);
    REQUIRE(a.size()==b.size());
    bool hit=false;
    for (std::size_t i=0;i<a.size();++i) {
        CHECK(a[i].pos==b[i].pos);
        const glm::dvec2 p=origin+glm::dvec2(a[i].pos.x,a[i].pos.z);
        if (glm::distance(p,centre)<.0001 && a[i].pos.y==pool->surface) hit=true;
    }
    CHECK(hit);
    CHECK(gen::cellTerrainQuads(land,grid::cellAt(centre.x,centre.y),2)>=16);

    // Distant pools follow the same triangles as the far terrain. The
    // helper must also work when output appends to the terrain itself.
    const auto tile=glm::floor(centre/2048.)*2048.;
    std::vector<Vertex> far;
    gen::TerrainSurface surface(far,32,2048.);
    gen::addTerrainPatch(far,land,tile,2048.,32,60.f,0.,nullptr,true,&surface);
    const auto first=far.size();
    gen::addFarPools(far,land,tile,2048.,surface);
    REQUIRE(far.size()>first);
    bool footprint=false;
    for (auto k=first;k<far.size();k+=3) {
        const auto& p=far[k].pos;
        const auto& q=far[k+1].pos;
        const auto& r=far[k+2].pos;
        CHECK(std::isfinite(p.y));
        CHECK(glm::cross(q-p,r-p).y>=-.003f);
        const auto at=tile+glm::dvec2(p.x,p.z);
        footprint|=glm::distance(at,centre)<=pool->reach();
    }
    CHECK(footprint);
    const auto capped=far.size();
    gen::addFarPools(far,land,tile,8192.,surface);
    CHECK(far.size()==capped);
}

TEST_CASE("small lakes: recessed banks agree with the graded shore, meadow and plant line") {
    const auto& plan=planOf(town::planet(42).front());
    const auto& land=plan.island();
    const auto* field=land.ponds().field();
    REQUIRE(field);
    int inlets=0,wet=0,plants=0,stones=0;
    for (int i=0;i<33*31 && inlets<20;++i) {
        const auto origin=glm::dvec2(i%33-16,i/33-15)*20480.;
        field->visit(land,origin,1024.,[&](const terrain::Pond& lake) {
            if (std::abs(lake.inlet)<.21f) return;
            ++inlets;
            const auto cell=grid::cellAt(lake.centre.x,lake.centre.y);
            const auto tile=grid::cellOrigin(cell);
            for (int k=0;k<32;++k) {
                const double a=k*2.*std::numbers::pi/32;
                const auto edge=lake.edge({std::cos(a),std::sin(a)});
                const auto out=glm::normalize(edge-lake.centre);
                CHECK(std::abs(lake.bank(edge))<.001);
                CHECK(std::abs(land.ground(edge)-lake.surface)<.01);
                CHECK(land.lakeDepth(edge-out)>0.);
                CHECK_FALSE(land.inlandWaterLevel(edge+out));
                CHECK(grid::cellAt(edge.x,edge.y)==cell);
                wet+=gen::meadowAt(land,edge+out).shore>.35;
            }
            std::vector<gen::Plant> grass;
            gen::margin::reeds(grass,land,cell,0);
            for (const auto& p:grass) {
                const auto at=tile+glm::dvec2(p.pos.x,p.pos.z);
                if (std::abs(lake.bank(at))>3.) continue;
                ++plants;
                CHECK(std::abs(land.ground(at)-p.pos.y)<.06);
            }
            std::vector<Vertex> rocks;
            gen::addPondStones(rocks,plan,cell,0);
            for (const auto& v:rocks) {
                if (v.material!=std::uint32_t(Material::Rock)) continue;
                const auto at=tile+glm::dvec2(v.pos.x,v.pos.z);
                if (std::abs(lake.bank(at))<5.) ++stones;
            }
        });
    }
    MESSAGE(inlets << " small ponds with a recessed bank, " << wet << " meadow samples, "
            << plants << " reed clusters, " << stones << " rock vertices");
    CHECK(inlets>=20);
    CHECK(wet>inlets*16);
    CHECK(plants>inlets*12);
    CHECK(stones>inlets*100);
}
