#pragma once

#include "gen/greenway_kerbs.hpp"
#include "gen/trails.hpp"

namespace {
void checkFootbridge(const town::Plan& plan,grid::CellCoord cell,bool rail) {
    const auto park=gen::greenway::survey(plan,cell);
    REQUIRE(park.bridge);
    const auto& b=*park.bridge;
    REQUIRE(b.rail==rail);
    if (rail) CHECK(plan.nearRail(b.centre,.1));
    else {
        bool crossed=false;
        for (const auto& ref:plan.roadsNear(cell).roads) {
            const auto& road=*ref.road;
            if (road.width<8.) continue;
            for (std::size_t k=1;k<road.pts.size();++k) {
                if (town::segmentDistance(b.centre,road.pts[k-1],road.pts[k])>.1) continue;
                CHECK(b.span>=road.halfCorridor()+2.9);
                crossed=true;
            }
        }
        CHECK(crossed);
    }
    for (int lod=0;lod<3;++lod) {
        std::vector<Vertex> deck;
        b.mesh(deck,park.origin,lod,false);
        mesh_checks::checkValid(deck);
    }
    phys::World world;
    world.addStatic(gen::cellColliders(plan,cell));
    // Follow the full length, including both ramp transitions. The same
    // support height must be found in the streamed world as in the mesh.
    for (double offset:{-.77,0.,.77}) for (int k=-64;k<=64;++k) {
        const double x=k*b.reach/64.;
        const auto p=b.centre+x*b.axis+offset*glm::dvec2(-b.axis.y,b.axis.x);
        const double t=std::max(0.,(std::abs(x)-b.span)/(b.reach-b.span));
        const double h=glm::mix(b.deck,x<0. ? b.left : b.right,t);
        CAPTURE(x); CAPTURE(offset);
        CHECK(grid::cellAt(p.x,p.y)==cell);
        CHECK(std::abs(world.groundBelow(p.x,p.y,h+1.6,h-1.)-h)<.18);
        if (k<64) {
            const float stride=float(b.reach/64.);
            const auto run=world.sphereCast({p.x,h+1.18,p.y},{b.axis.x,0.f,b.axis.y},stride,.41f);
            CHECK(run>=stride-.01f);
        }
    }
    const auto p=b.centre;
    const auto ground=world.groundBelow(p.x,p.y,b.deck-1.,b.deck-16.);
    CHECK(b.deck-ground>(rail ? 8. : 6.));
}

void checkGarden(const town::Plan& plan,glm::dvec2 point) {
    const auto* garden=plan.metroPark(town::layoutAt(point));
    REQUIRE(garden);
    // A single slab grid must survive changes of cell and mesh resolution,
    // even millions of metres from the origin. Check sub-millimetre accuracy.
    const auto axis=garden->along;
    const glm::dvec2 side(-axis.y,axis.x);
    std::optional<glm::dvec2> anchor;
    for (double fraction:{-.29,.29}) for (int lod=0;lod<3;++lod) {
        const auto p=garden->centre+fraction*garden->radius.x*axis;
        const auto cell=grid::cellAt(p.x,p.y);
        std::vector<Vertex> ground,walk;
        gen::TerrainSurface terrain(ground,gen::terrainQuads(lod),grid::kCellSize);
        gen::addTerrain(ground,plan.island(),cell,lod,nullptr,&terrain);
        gen::addTrails(walk,plan,cell,lod,terrain);
        int slabs=0;
        double error=0.;
        for (const auto& v:walk) if (v.material==std::uint32_t(Material::Paving)) {
            const auto d=grid::cellOrigin(cell)-garden->centre+glm::dvec2(v.pos.x,v.pos.z);
            const auto offset=glm::dvec2(v.uv)-glm::dvec2(glm::dot(d,side),glm::dot(d,axis));
            if (!anchor) anchor=offset;
            error=std::max(error,glm::distance(offset,*anchor));
            CHECK(v.uv.x>.16f);
            ++slabs;
        }
        CHECK(slabs>0);
        CHECK(error<.0005);
    }
    const auto tile=town::layoutAt(point);
    const auto origin=glm::dvec2(tile)*town::kLayoutSize;
    const auto first=grid::cellAt(origin.x,origin.y);
    std::set<std::uint64_t> exits;
    for (int z=0;z<town::kCellsPerLayoutSide;++z) for (int x=0;x<town::kCellsPerLayoutSide;++x) {
        const grid::CellCoord c{first.x+x,first.z+z};
        const auto park=gen::greenway::survey(plan,c);
        for (const auto& w:park.paths) {
            if (!w.sidewalk || !gen::onTrail(garden,w.from,1.) || !exits.insert(w.id).second) continue;
            for (int k=0;k<=32;++k) {
                const auto p=glm::mix(w.from,w.to,k/32.);
                const auto section=gen::greenway::survey(plan,grid::cellAt(p.x,p.y));
                CHECK(section.paved(p));
                CHECK_FALSE(section.driveway(p));
                CHECK_FALSE(plan.waterReserved(p,2.));
                CHECK_FALSE(garden->onPitch(p,2.));
            }
        }
    }
    CHECK(exits.size()>=2);
}
} // namespace
