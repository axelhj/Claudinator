#pragma once

#include "gen/greenway_kerbs.hpp"
#include "gen/trails.hpp"
#include "gen/park_gates.hpp"

namespace {
bool atSidewalk(const town::Plan& plan,glm::dvec2 p) {
    for (const auto& ref:plan.roadsNear(grid::cellAt(p.x,p.y),24.).roads) {
        const auto& road=*ref.road;
        if (road.grade || road.highwayRoute() || road.sidewalk<gen::greenway::sidewalkWidth) continue;
        for (std::size_t k=1;k<road.pts.size();++k) {
            const auto distance=town::segmentDistance(p,road.pts[k-1],road.pts[k]);
            if (std::abs(distance-road.halfCorridor()+.21)<.01) return true;
        }
        if (road.deadEnd && !road.pts.empty()) {
            const auto outer=gen::roadparts::bulbRadius(road)+road.sidewalk;
            if (std::abs(glm::distance(p,road.pts.back())-outer+.21)<.01) return true;
        }
    }
    return false;
}

// Trace exact endpoint joins, including the turns on a return path.
// The approach must reach an actual sidewalk without an abrupt step,
// a bollard, a handrail or a tree obstructing the middle of the walk.
void checkApproaches(const town::Plan& plan,const gen::greenway::Park& park,phys::World& world) {
    const auto& b=*park.bridge;
    gen::TerrainProbe terrain(plan.island());
    std::set<std::uint64_t> loaded;
    for (double sign:{-1.,1.}) {
        const auto out=b.axis*sign;
        auto at=b.centre+out*b.reach(sign);
        double h=sign<0. ? b.left : b.right;
        bool linked=false;
        for (int leg=0;leg<3 && !linked;++leg) {
            const auto it=std::find_if(park.paths.begin(),park.paths.end(),[&](const auto& w){return w.from==at;});
            REQUIRE(it!=park.paths.end());
            const auto length=glm::distance(it->to,at);
            REQUIRE(length>=5.);
            const auto axis=(it->to-at)/length;
            if (!leg) CHECK(glm::dot(axis,out)>.999);
            // The street mesh is owned by its centreline cell. Load
            // neighbours at seams before stepping beyond the path lip.
            if (it->sidewalk) {
                const auto lo=grid::cellAt(it->to.x-17.,it->to.y-17.);
                const auto hi=grid::cellAt(it->to.x+17.,it->to.y+17.);
                for (int j=lo.z;j<=hi.z;++j) for (int i=lo.x;i<=hi.x;++i) {
                    const grid::CellCoord next{i,j};
                    if (grid::cellOrigin(next)!=park.origin && loaded.insert(grid::pack(i,j)).second)
                        world.addStatic(gen::cellColliders(plan,next));
                }
            }
            const auto steps=int(std::ceil(length/.5));
            for (int k=0;k<=steps+int(it->sidewalk);++k) {
                const auto p=k>steps ? it->to+axis*.4 : glm::mix(at,it->to,double(k)/steps);
                CAPTURE(p.x); CAPTURE(p.y);
                CHECK(park.paved(p));
                CHECK_FALSE(park.driveway(p,2.));
                CHECK_FALSE(plan.waterReserved(p,2.));
                const auto floor=terrain.height(p);
                const auto support=world.groundBelow(p.x,p.y,floor+1.5,floor-1.);
                CHECK(std::abs(support-h)<.18);
                h=support;
                const auto step=float(length/steps);
                CHECK(world.sphereCast({p.x,h+1.,p.y},{axis.x,0.f,axis.y},step,.41f)>=step-.01f);
            }
            at=it->to;
            linked=it->sidewalk;
        }
        REQUIRE(linked);
        CHECK(glm::dot(at-b.centre,out)>0.);
        CHECK(atSidewalk(plan,at));
    }
}

void checkParkExits(const town::Plan& plan,const gen::greenway::Footbridge& b) {
    const auto tile=town::layoutAt(b.centre);
    const auto* garden=plan.metroPark(tile);
    REQUIRE(garden);
    gen::greenway::Gates gates(plan,*garden,tile);
    const auto roads=plan.roadsNear(b.centre-1300.,b.centre+1300.);
    for (double sign:{-1.,1.}) {
        const auto foot=b.centre+sign*b.reach(sign)*b.axis;
        const auto end=gen::parkGate(*garden,sign>0.);
        CHECK(glm::dot(end-foot,sign*b.axis)>=3.59);
        // Follow the rendered dirt loop in each direction from the end
        // of the tiled walk, stopping at the first motorway shoulder.
        const auto along=garden->along;
        const glm::dvec2 side(-along.y,along.x);
        const auto reachesExit=[&](int direction) {
            auto last=end;
            for (int i=1;i<=400;++i) {
                const auto angle=std::numbers::pi*((sign<0. ? 1. : 0.)+direction*i/200.);
                const auto p=garden->centre+gen::pathRadius(angle)*
                    (along*(garden->radius.x*std::cos(angle))+side*(garden->radius.y*std::sin(angle)));
                for (const auto& ref:roads.roads) if (ref.road->highwayRoute()) {
                    const auto& line=ref.road->pts;
                    for (std::size_t k=1;k<line.size();++k)
                        if (town::segmentDistance(p,line[k-1],line[k])<ref.road->halfCorridor()+1.65) return false;
                }
                for (const auto& w:gates.paths)
                    if (w.sidewalk && town::segmentDistance(w.from,last,p)<.6 && atSidewalk(plan,w.to)) return true;
                last=p;
            }
            return false;
        };
        REQUIRE((reachesExit(-1) || reachesExit(1)));
    }
    // Also shorten the same tiled arm to put its path junction just
    // inside a full-length ramp. The railings must retreat with the ramp,
    // leaving a usable 3.6 m landing and an unobstructed crossing path.
    gen::roadparts::Near near;
    near.net=&plan.roads();
    for (const auto& ref:roads.roads) near.roads.push_back(ref.road);
    near.collectBulbs();
    gates.crossings.clear();
    const auto end=b.centre+b.axis*(b.rightReach+1.);
    gates.crossMotorways(plan,*garden,near,b.centre-b.axis*(b.leftReach+5.),end);
    REQUIRE(gates.crossings.size()==1);
    const auto& shortArm=gates.crossings.front();
    const auto foot=shortArm.centre+shortArm.axis*shortArm.rightReach;
    CHECK(shortArm.rightReach<b.rightReach);
    CHECK(std::abs(glm::distance(foot,end)-3.6)<.001);
    for (double offset:{-1.1,0.,1.1}) CHECK_FALSE(shortArm.contains(end+b.axis*offset,.5));
}

void checkFootbridge(const town::Plan& plan,grid::CellCoord cell,bool rail,bool tiled=false) {
    const auto park=gen::greenway::survey(plan,cell);
    if (tiled) REQUIRE(park.crossings.size()==1);
    else REQUIRE(park.bridge);
    const auto& b=tiled ? park.crossings.front() : *park.bridge;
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
    if (tiled) checkParkExits(plan,b);
    for (int lod=0;lod<3;++lod) {
        if (tiled) {
            std::vector<Vertex> ground,path;
            gen::TerrainSurface terrain(ground,gen::terrainQuads(lod),grid::kCellSize);
            gen::addTerrain(ground,plan.island(),cell,lod,nullptr,&terrain);
            gen::addTrails(path,plan,cell,lod,terrain,park);
            bool before=false,after=false;
            for (const auto& v:path) if (v.material==std::uint32_t(Material::Paving)) {
                const auto p=park.origin+glm::dvec2(v.pos.x,v.pos.z)-b.centre;
                const auto x=glm::dot(p,b.axis);
                CHECK(std::abs(x)>b.reach(x)-.10);
                before|=std::abs(x+b.leftReach)<.1;
                after|=std::abs(x-b.rightReach)<.1;
            }
            CHECK(before);
            CHECK(after);
        }
        std::vector<Vertex> deck;
        b.mesh(deck,park.origin,lod,false);
        mesh_checks::checkValid(deck);
    }
    phys::World world;
    world.addStatic(gen::cellColliders(plan,cell));
    if (!tiled) checkApproaches(plan,park,world);
    // Follow the full length, including both ramp transitions. The same
    // support height must be found in the streamed world as in the mesh.
    for (double offset:{-.77,0.,.77}) for (int k=-64;k<=64;++k) {
        const double x=k*b.reach(k)/64.;
        const auto p=b.centre+x*b.axis+offset*glm::dvec2(-b.axis.y,b.axis.x);
        const double t=std::max(0.,(std::abs(x)-b.span)/(b.reach(x)-b.span));
        const double h=glm::mix(b.deck,x<0. ? b.left : b.right,t);
        CAPTURE(x); CAPTURE(offset);
        CHECK(grid::cellAt(p.x,p.y)==cell);
        CHECK(std::abs(world.groundBelow(p.x,p.y,h+1.6,h-1.)-h)<.18);
        if (k<64) {
            const float stride=float(b.reach(k)/64.);
            const auto run=world.sphereCast({p.x,h+1.18,p.y},{b.axis.x,0.f,b.axis.y},stride,.41f);
            CHECK(run>=stride-.01f);
        }
    }
    if (tiled) {
        // Follow the curved dirt path across the landing, including
        // both edges of the walk beside the ends of the railings.
        const auto* garden=plan.metroPark(town::layoutAt(b.centre));
        REQUIRE(garden);
        const auto at=gen::parkGate(*garden,true);
        const auto loop=grid::cellAt(at.x,at.y);
        if (loop!=cell) world.addStatic(gen::cellColliders(plan,loop));
        gen::TerrainProbe terrain(plan.island());
        const glm::dvec2 side(-garden->along.y,garden->along.x);
        for (double offset:{-1.1,0.,1.1}) for (int k=-24;k<=24;++k) {
            const double angle=k*.001;
            const auto v=garden->along*(garden->radius.x*std::cos(angle))+side*(garden->radius.y*std::sin(angle));
            const auto q=garden->centre+v*gen::pathRadius(angle)+offset*garden->along;
            CHECK_FALSE(b.contains(q,.5));
            const auto h=terrain.height(q);
            CHECK(std::abs(world.groundBelow(q.x,q.y,h+1.6,h-1.)-h)<.08);
            const auto clear=world.sphereCast({q.x,h+1.,q.y},{side.x,0.f,side.y},.4f,.42f);
            CHECK(clear>=.39f);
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
        gen::addTrails(walk,plan,cell,lod,terrain,gen::greenway::survey(plan,cell));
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
