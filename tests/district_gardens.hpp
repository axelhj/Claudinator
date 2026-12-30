#pragma once

#include "district_view.hpp"
#include "gen/boardwalk.hpp"
#include "gen/lake_groves.hpp"
#include "gen/plant_site.hpp"
#include "gen/vegetation.hpp"
#include "mesh_checks.hpp"

namespace {

template<class Visit>
void shoreCells(const terrain::Pond& lake,Visit visit) {
    const auto lo=lake.centre-lake.reach(),hi=lake.centre+lake.reach();
    const auto a=grid::cellAt(lo.x,lo.y),b=grid::cellAt(hi.x,hi.y);
    for (int z=a.z;z<=b.z;++z) for (int x=a.x;x<=b.x;++x) visit(grid::CellCoord{x,z});
}

void checkEmbankment(const town::Plan& plan,const town::Waterfront& walk) {
    const auto& lake=plan.island().ponds().all()[walk.pond];
    std::array<std::size_t,4> triangles{};
    for (int k=0;k<4;++k) {
        const bool collision=k==3;
        const int lod=collision ? 0 : k;
        CAPTURE(k);
        std::size_t top=0,peak=0;
        shoreCells(lake,[&](grid::CellCoord cell) {
            std::vector<Vertex> mesh;
            const gen::TerrainSurface empty(mesh,1,grid::kCellSize);
            gen::addBoardwalks(mesh,plan,cell,lod,empty,collision);
            if (mesh.empty()) return;
            mesh_checks::checkValid(mesh,.85f);
            for (const auto& v:mesh)
                if (v.normal.y>.99f && v.pos.y==walk.height &&
                    v.material==unsigned(Material::Paving) && (v.windowId>>16)==0x5351) ++top;
            triangles[k]+=mesh.size()/3;
            peak=std::max(peak,mesh.size()/3);
        });
        CHECK(top==walk.ring.size()*6);
        CHECK(peak<32000);
    }
    MESSAGE("shore triangles near ",triangles[0],", middle ",triangles[1],", far ",triangles[2],
            ", collision ",triangles[3],", total stations ",walk.ring.size());
    CHECK(triangles[0]>triangles[1]);
    CHECK(triangles[1]>triangles[2]*2);
    CHECK(triangles[3]<triangles[0]);
}

} // namespace

TEST_CASE("districts: paved urban shores retain complete walking circuits and leave some lakes natural" * doctest::test_suite("full")) {
    using namespace town;
    const auto& plan=planOf(planet(42).front());
    int basins=0,walks=0,gates=0;
    for (const auto& lake:plan.island().ponds().all()) {
        if (!lake.urban || lake.half.x<180.) continue;
        ++basins;
        const auto* path=views::districts::circuit(plan,lake);
        if (!path) continue;
        const auto& site=*path;
        CHECK(site.width>2.45);
        REQUIRE_FALSE(site.entrances.empty());
        REQUIRE(site.ring.size()>200);
        auto prev=site.ring.back();
        for (const auto& q:site.ring) {
            CHECK(std::abs(lake.bank(q.edge(.78)))<.001);
            CHECK(glm::length(q.at-prev.at)<6.);
            CHECK(glm::dot(q.at-prev.at,q.edge(-site.width)-prev.edge(-site.width))>0.);
            CHECK(plan.island().ground(q.edge(site.width))+.1<site.height);
            prev=q;
        }
        for (const auto& gate:site.entrances) {
            REQUIRE(gate.station<site.ring.size());
            CHECK(gate.sidewalk);
            const auto view=plan.roadsNear(gate.end-25.,gate.end+25.);
            bool joins=false;
            for (const auto& ref:view.roads) {
                const auto& road=*ref.road;
                if (road.slip || road.highwayRoute() || road.sidewalk<1.) continue;
                for (std::size_t k=1;k<road.pts.size();++k) {
                    const double d=segmentDistance(gate.end,road.pts[k-1],road.pts[k]);
                    if (std::abs(d-(road.width+road.sidewalk)*.5)<.01) joins=true;
                }
            }
            CHECK(joins);
            ++gates;
        }
        REQUIRE(site.bays.size()>=5);
        for (const auto& a:site.bays) {
            const auto p=site.ring[a.station].at;
            CHECK(site.clearOfGates(p,7.99));
            for (const auto& b:site.bays) if (&a!=&b)
                CHECK(glm::distance(p,site.ring[b.station].at)>65.);
        }
        if (!walks++) checkEmbankment(plan,site);
    }
    MESSAGE(walks," promenades on ",basins," broad urban lakes, served by ",gates," sidewalk connections");
    CHECK(walks>=2);
    CHECK(walks<basins);
    CHECK(gates>walks);
}

TEST_CASE("districts: lake groves keep mature trees clear of the shore and across level changes" * doctest::test_suite("full")) {
    const auto& plan=planOf(town::planet(42).front());
    int trees=0;
    for (const auto& lake:plan.island().ponds().all()) {
        if (!lake.urban || lake.half.x<180.) continue;
        shoreCells(lake,[&](grid::CellCoord cell) {
            const auto origin=grid::cellOrigin(cell);
            gen::PlantSite near{plan,cell,origin,{},{},{},true,{}};
            gen::PlantSite far{plan,cell,origin,{},{},{},false,{}};
            gen::lakeGroves(near);
            gen::lakeGroves(far);
            std::size_t n=0;
            for (const auto& tree:near.out) {
                if (!gen::hasImpostor(tree.model)) continue;
                REQUIRE(n<far.out.size());
                CHECK(far.out[n].model==tree.model);
                CHECK(far.out[n].pos==tree.pos);
                CHECK(far.out[n].scale==tree.scale);
                const auto p=origin+glm::dvec2(tree.pos.x,tree.pos.z);
                CHECK(grid::cellAt(p.x,p.y)==cell);
                CHECK(lake.bank(p)>8.69);
                ++n;
            }
            CHECK(n==far.out.size());
            trees+=int(n);
        });
        break;
    }
    CHECK(trees>30);
}

TEST_CASE("districts: desert parks have palms, undergrowth and seats with two open crossing paths" * doctest::test_suite("full")) {
    const auto& plan=planOf(town::planet(42)[town::kDesertRegion]);
    int palms=0,shrubs=0,seats=0,shown=0;
    for (const auto& metro:plan.metro().metros()) {
        const auto cell=grid::cellAt(metro.centre.x,metro.centre.y);
        for (int z=-1;z<=1;++z) for (int x=-1;x<=1;++x) {
            const grid::CellCoord key{cell.x+x,cell.z+z};
            const auto origin=grid::cellOrigin(key);
            gen::PlantSite site{plan,key,origin,{},{},gen::planCell(plan,key),true,{}};
            const auto roads=plan.roadsNear(key,88.);
            for (const auto& r:roads.roads) site.roads.push_back(r.road);
            gen::courtyardPalms(site);
            if (site.out.empty()) continue;
            const auto plots=plan.plotsAt(key);
            const auto instances=gen::plantCell(plan,key,1);
            for (const auto& t:site.out) {
                const auto p=origin+glm::dvec2(t.pos.x,t.pos.z);
                REQUIRE(grid::cellAt(p.x,p.y)==key);
                bool open=false;
                for (const auto& ref:plots.plots) {
                    const auto& lot=*ref.plot;
                    if (!gen::isPark(lot)) continue;
                    const auto across=std::abs(glm::dot(p-lot.centre,lot.right()));
                    const auto along=std::abs(glm::dot(p-lot.centre,lot.front));
                    if (across<lot.size.x*.5 && along<lot.size.y*.5 && across>1.8 && along>1.8) open=true;
                }
                CHECK(open);
                if (t.model==gen::Model::Bench) ++seats;
                else if (t.model==gen::Model::PalmettoA) ++shrubs;
                else {
                    CHECK(t.model>=gen::Model::PalmA);
                    CHECK(t.model<=gen::Model::PalmC);
                    ++palms;
                    for (const auto& group:instances.groups) if (group.model==t.model)
                        for (unsigned j=group.first;j<group.first+group.count;++j)
                            if (instances.data[j].pos==t.pos) ++shown;
                }
            }
        }
        if (palms>=60) break;
    }
    MESSAGE(palms," palms with ",shrubs," palmettos and ",seats," benches, ",shown," matching streamed trunks");
    CHECK(palms>=30);
    CHECK(shrubs>=20);
    CHECK(seats>0);
    CHECK(shown>palms*.6);
}
