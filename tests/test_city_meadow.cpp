#include "gen/city_meadow.hpp"
#include "gen/cell.hpp"
#include "gen/terrain_mesh.hpp"
#include "gen/vegetation.hpp"
#include "mesh_checks.hpp"
#include "physics.hpp"
#include "province_survey.hpp"
#include "road_surface.hpp"

#include <doctest.h>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <set>

TEST_CASE("greenways: gravel paths and hardwood groves fill open Midtown seams" * doctest::test_suite("full")) {
    const auto p=glm::dvec2(-3826286.8,3833369.);
    const auto frame=town::province::around(town::planet(42)[0],p);
    const town::Plan plan(frame);
    const auto cell=grid::cellAt(p.x,p.y);
    int trees=0,joints=0,hedges=0;
    std::set<std::uint64_t> ids;
    double elapsed=0.,longest=0.;
    std::optional<gen::greenway::Walk> main;
    const auto survey=std::getenv("TOWN_MEADOW_SURVEY")!=nullptr;
    for (int j=-2;j<=2;++j) for (int i=-2;i<=2;++i) {
        const grid::CellCoord c{cell.x+i,cell.z+j};
        const auto origin=grid::cellOrigin(c);
        std::vector<gen::Plant> plants;
        const auto start=std::chrono::steady_clock::now();
        const auto park=gen::greenway::survey(plan,c,&plants);
        elapsed+=std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();
        std::vector<Vertex> v;
        MeshBuilder m(v);
        std::vector<gen::FencePanel> fences;
        park.borders(m,plan,1,&fences);
        hedges+=int(fences.size());
        for (const auto& t:plants) {
            const auto q=origin+glm::dvec2(t.pos.x,t.pos.z);
            CHECK_FALSE(park.paved(q,1.3));
            trees+=gen::hasImpostor(t.model);
        }
        for (const auto& w:park.paths) {
            const auto a=grid::cellAt(w.from.x,w.from.y),b=grid::cellAt(w.to.x,w.to.y);
            if (a!=c && b!=c) continue;
            const auto length=glm::distance(w.from,w.to);
            if (length>longest) { longest=length; main=w; }
            if (!ids.insert(w.id).second) ++joints;
            const auto roads=plan.roadsNear(c,114.);
            for (double t:{0.,.25,.5,.75,1.}) {
                const auto q=glm::mix(w.from,w.to,t);
                CHECK(park.paved(q));
                CHECK_FALSE(plan.waterReserved(q,2.));
                for (const auto& street:roads.roads) {
                    const auto& road=*street.road;
                    double gap=999.;
                    for (std::size_t k=1;k<road.pts.size();++k)
                        gap=std::min(gap,town::segmentDistance(q,road.pts[k-1],road.pts[k]));
                    CHECK(gap>road.halfCorridor()+gen::greenway::half);
                }
            }
        }
        if (survey) std::printf("STUDY %d %d links %zu plants %zu hedges %zu\n",
                                i,j,park.paths.size(),plants.size(),fences.size());
    }
    MESSAGE("Across 25 Midtown cells, ",ids.size()," paths, ",trees," trees, ",hedges,
            " hedge panels, ",joints," seam observations, survey ",elapsed*40.," ms per cell");
    CHECK(trees>90);
    CHECK(hedges>0);
    CHECK(joints>0);
    REQUIRE(main);
    const auto w=*main;
    const auto c=grid::cellAt(w.from.x,w.from.y),d=grid::cellAt(w.to.x,w.to.y);
    const auto direction=glm::normalize(w.to-w.from);
    const glm::dvec2 side(-direction.y,direction.x);
    phys::World world;
    for (int x=std::min(c.x,d.x);x<=std::max(c.x,d.x);++x)
        for (int z=std::min(c.z,d.z);z<=std::max(c.z,d.z);++z)
            world.addStatic(gen::cellColliders(plan,{x,z}));
    std::shared_ptr<town::DrivePaving> surface;
    for (double across:{-1.,0.,1.}) {
        for (int k=0;k<110;++k) {
            const auto q=glm::mix(w.from,w.to,double(k)/109.)+side*across;
            const auto h=plan.island().ground(q);
            CHECK(town::pavedForDriving(plan,{q.x,h,q.y},&surface));
            CHECK(std::abs(world.groundBelow(q.x,q.y,h+1.5,h-2.)-h)<.18);
        }
    }
}
