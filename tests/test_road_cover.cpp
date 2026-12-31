#include "gen/city_ground.hpp"
#include "gen/driveways.hpp"
#include "gen/front_walk.hpp"
#include "gen/grass.hpp"
#include "gen/vegetation.hpp"
#include "gen/plant_roads.hpp"
#include "gen/metro_skyline.hpp"
#include "gen/road_mesh.hpp"
#include "gen/road_parts.hpp"
#include "gen/signs.hpp"
#include "gen/colliders.hpp"
#include "gen/terrain_mesh.hpp"
#include "shared_plan.hpp"

#include <doctest.h>
#include <algorithm>
#include <cmath>
#include <map>

namespace {

double top(const std::vector<Vertex>& mesh, Material material, glm::dvec2 p) {
    double y = -1.e6;
    const auto xz = [](auto q) { return glm::dvec2(q.x,q.z); };
    const auto cross = [](auto a, auto b) { return a.x*b.y - a.y*b.x; };
    for (std::size_t k = 0; k < mesh.size(); k += 3) {
        if (mesh[k].material != std::uint32_t(material)) continue;
        const auto a = mesh[k].pos, b = mesh[k+1].pos, c = mesh[k+2].pos;
        const auto u = xz(b)-xz(a), v = xz(c)-xz(a), q = p-xz(a);
        const double area = cross(u,v);
        if (std::abs(area) < 1.e-8) continue;
        const double s = cross(q,v)/area, t = cross(u,q)/area;
        if (s >= -1.e-6 && t >= -1.e-6 && s+t <= 1.+1.e-6)
            y = std::max(y, a.y*(1.-s-t) + b.y*s + c.y*t);
    }
    return y;
}

TEST_CASE("road cover: a local street and its end cap stay above sloping grass") {
    const auto& plan = plan42();
    for (const auto world : {glm::dvec2(-28092.75,4508.25), glm::dvec2(-10325.75,39696.25)}) {
        const auto cell = grid::cellAt(world.x,world.y);
        const auto p = world-grid::cellOrigin(cell);
        const gen::CityGround city(plan,cell);
        for (int lod : {0,1,2}) {
            INFO("At " << world.x << ", " << world.y << " LOD " << lod);
            std::vector<Vertex> ground, bed;
            gen::TerrainSurface surface(ground,gen::terrainQuads(lod),grid::kCellSize);
            gen::addTerrain(ground,plan.island(),cell,lod,&city,&surface);
            gen::addRoadBed(bed,plan,cell,surface,city.roads());
            const double terrain = top(ground,Material::Ground,p);
            REQUIRE(terrain > 0.);
            CHECK(top(bed,Material::Asphalt,p)-terrain == doctest::Approx(.075).epsilon(.0001));
        }
    }
}

TEST_CASE("road cover: opposite cells supply their own street bed right up to a mixed LOD seam") {
    const auto& plan = plan42();
    town::Road street{town::RoadKind::Street, 6., 1.5, 1, false, {{220.,70.},{292.,124.}}};
    town::RoadView view;
    view.roads.push_back({&street, std::uint64_t(-1)});
    const glm::dvec2 mid(256.,97.), axis(.8,.6), across(-.6,.8);
    for (int lod : {0,1,2}) for (double offset : {-2.9,0.,2.9,3.2}) for (double dx : {-.01,.01}) {
        const auto world = mid + offset*across + axis*((dx-offset*across.x)/axis.x);
        const auto cell = grid::cellAt(world.x,world.y);
        const auto p = world-grid::cellOrigin(cell);
        std::vector<Vertex> ground, bed;
        gen::TerrainSurface surface(ground,gen::terrainQuads(lod),grid::kCellSize);
        gen::addTerrain(ground,plan.island(),cell,lod,nullptr,&surface);
        gen::addRoadBed(bed,plan,cell,surface,view);
        const double height = top(bed,Material::Asphalt,p);
        INFO("LOD " << lod << " offset " << offset << " dx " << dx);
        if (offset > 3.) CHECK(height < -1.e5);
        else CHECK(height-top(ground,Material::Ground,p) == doctest::Approx(.075).epsilon(.0001));
    }
}

TEST_CASE("road cover: pavement spans both sides of cell seams after distant intersections trim the street") {
    const auto& plan=planOf(town::planet(42).front());
    using V=glm::dvec2;
    // At the first passage the two cells see different upstream T junctions.
    // Originating each strip at the visible cut lost 1.043 m at the seam.
    for (auto target:{V(-69121.22,92665.91),V(-109979.95,39677.35),V(-26368.,113086.)}) {
        INFO("Approach at " << target.x << ", " << target.y);
        V along{},centre{},edge{};
        double nearest=15.;
        const auto roads=plan.roadsNear(target-16.,target+16.);
        for (auto ref:roads.roads) {
            const auto& r=*ref.road;
            if (r.sidewalk<1.) continue;
            for (std::size_t k=1;k<r.pts.size();++k) {
                const auto a=r.pts[k-1],b=r.pts[k];
                const auto q=town::closestOnSegment(target,a,b);
                const double d=glm::distance(q,target);
                if (d>=nearest || d<.1) continue;
                nearest=d;
                along=glm::normalize(b-a);
                edge=(target-q)/d;
                centre=q+edge*((r.width+r.sidewalk)*.5);
            }
        }
        REQUIRE(nearest<15.);
        struct Tile { V origin; std::vector<Vertex> mesh[2]; };
        std::map<std::pair<int,int>,Tile> tiles;
        for (double dx:{-20.,20.}) for (double dz:{-20.,20.}) {
            const auto cell=grid::cellAt(centre.x+dx,centre.y+dz);
            const auto [it,inserted]=tiles.try_emplace(std::pair{cell.x,cell.z});
            if (!inserted) continue;
            auto& tile=it->second;
            tile.origin=grid::cellOrigin(cell);
            for (int lod:{0,1}) gen::addRoads(tile.mesh[lod],plan,cell,lod,false);
        }
        REQUIRE(tiles.size()>=2);
        for (int pair:{0,1,2,3}) for (double across:{-.37,0.,.37}) {
            double previous=0.;
            for (int i=-75;i<=75;++i) {
                const V at=centre+along*(.06*i)+edge*across;
                double surface=-1.e6;
                for (const auto& [key,tile]:tiles) {
                    const int lod=(pair>>((key.first^key.second)&1))&1;
                    const double y=top(tile.mesh[lod],Material::Paving,at-tile.origin);
                    surface=std::max(surface,y-gen::roadparts::roadLodLift(lod));
                }
                CAPTURE(pair);
                CAPTURE(i);
                REQUIRE(surface>0.);
                if (i!=-75) CHECK(std::abs(surface-previous)<.03);
                previous=surface;
            }
        }
    }
}

TEST_CASE("road cover: clip grass banks at the travelled strip and the rounded street end") {
    const auto& plan = plan42();
    // Find the collector ending on the cell seam. The adjacent block
    // widths can change, but this probe must still lie beyond its end.
    const glm::dvec2 anchor(-15425.75,4096.);
    const auto near=plan.roadsNear(grid::cellAt(anchor.x,anchor.y),50.);
    double distance=30.;
    glm::dvec2 cap{};
    for (const auto ref:near.roads) {
        const auto& r=*ref.road;
        if (r.kind!=town::RoadKind::Collector || r.pts.size()<2) continue;
        for (bool reverse:{false,true}) {
            const auto end=reverse ? r.pts.back() : r.pts.front();
            const auto prev=reverse ? r.pts[r.pts.size()-2] : r.pts[1];
            if (std::abs(end.y-anchor.y)>.01 || end.y<=prev.y || glm::distance(anchor,end)>=distance) continue;
            cap=end+glm::normalize(end-prev)*1.75;
            distance=glm::distance(anchor,end);
        }
    }
    REQUIRE(distance<30.);
    for (const auto world : {glm::dvec2(248.25,1111.25), glm::dvec2(-27006.75,-6046.75),cap}) {
        const auto cell = grid::cellAt(world.x,world.y);
        const auto p = world-grid::cellOrigin(cell);
        for (int lod : {0,1}) {
            INFO("At " << world.x << ", " << world.y << " LOD " << lod);
            std::vector<Vertex> faces;
            gen::addRoads(faces,plan,cell,lod,false);
            const double road = top(faces,Material::Asphalt,p);
            REQUIRE(road > 0.);
            CHECK(top(faces,Material::Ground,p) <= road+.001);
        }
    }
}

TEST_CASE("road cover: the farm near -471.9 8578.8 keeps paving and tyre strips clear") {
    const auto& plan = plan42();
    const auto cell = grid::cellAt(-471.9,8578.8);
    const auto origin = grid::cellOrigin(cell);
    const auto farms = gen::farmsteadsIn(plan,cell);
    REQUIRE(farms.size() == 1);
    const auto& farm = farms.front();
    const auto buildings = gen::planCell(plan,cell);
    REQUIRE(buildings.size() == 2);
    for (int lod : {0,1,2}) {
        INFO("LOD " << lod);
        const auto plants = gen::plantCell(plan,cell,lod);
        int grass = 0, obstructions = 0;
        for (const auto& group : plants.groups) {
            const bool tuft = gen::plantedGrass(group.model);
            if (!tuft && !gen::shrub(group.model) && !gen::hasImpostor(group.model)) continue;
            for (auto k = group.first; k < group.first+group.count; ++k) {
                const auto& t = plants.data[k];
                const glm::vec2 p(t.pos.x,t.pos.z);
                const auto d = origin+glm::dvec2(p)-farm.site;
                if (glm::length(d) > 32.) continue;
                grass += tuft;
                const double x = glm::dot(d,farm.side), z = glm::dot(d,farm.front);
                const float room = tuft ? 1.f : gen::shrub(group.model) ? t.scale : 1.1f;
                obstructions += x > -19.-room && x < 16.+room && z > 16.05-room && z < 19.95+room;
                obstructions += std::abs(x) < 1.85+room && z > -room && z < 16.05+room;
                for (const auto& b : buildings)
                    obstructions += b.walk.covers(p-b.centre,room) || b.drive.covers(p-b.centre,room);
            }
        }
        CHECK(obstructions == 0);
        if (!lod) CHECK(grass > 1000);
        if (lod == 2) continue;
        std::vector<Vertex> ground, paving;
        gen::TerrainSurface surface(ground,gen::cellTerrainQuads(plan.island(),cell,lod),grid::kCellSize);
        gen::addTerrain(ground,plan.island(),cell,lod,nullptr,&surface);
        gen::addFrontWalks(paving,plan,cell,lod,surface);
        for (const auto& b : buildings) {
            REQUIRE(b.drive.width > 0);
            for (float side : {-.8f,.8f}) {
                const auto point = [&](float t) {
                    return glm::dvec2(b.centre + b.drive.at(t) + side*b.drive.right());
                };
                const auto rut = point(.5f), joint = point(.96f);
                CHECK(top(paving,Material::DirtTrack,rut) > top(ground,Material::Ground,rut)+.03);
                REQUIRE(top(paving,Material::DirtTrack,joint) > 0.);
                CHECK(top(paving,Material::Concrete,joint) > top(paving,Material::DirtTrack,joint)+.005);
            }
        }
    }
}

TEST_CASE("road cover: the far end of a shared farm lane stays clear in a neighbouring cell") {
    const auto& plan = plan42();
    for (const auto& track : plan.tracks()) {
        const auto site = track.pts.front();
        const auto owner = grid::cellAt(site.x,site.y);
        for (const auto& farm : gen::farmsteadsIn(plan,owner)) {
            const auto corner = farm.site + 18.*farm.front - 18.*farm.side;
            const auto cell = grid::cellAt(corner.x,corner.y);
            if (owner == cell) continue;
            const gen::Driveways access(plan,cell,{});
            CHECK(access.blocked(glm::vec2(corner-grid::cellOrigin(cell)),.1f));
            return;
        }
    }
    FAIL("No cross-cell farm lane");
}

}

TEST_CASE("road cover: both cells meet at the same river bridge height for every LOD pairing") {
    const auto& plan=plan42();
    int seams=0,lanes=0;
    for (const auto& v:plan.roads().viaducts) {
        const auto& r=plan.roads().roads[v.road];
        if (!v.river || r.dirt || r.highwayRoute() || !r.grade) continue;
        double arc=0.;
        for (std::size_t k=1;k<r.pts.size();++k) {
            const auto a=r.pts[k-1],b=r.pts[k];
            const double len=glm::distance(a,b),start=arc;
            arc+=len;
            if (start>v.s1 || arc<v.s0 || len<gen::kRoadPiece) continue;
            const auto axis=(b-a)/len;
            for (double t=gen::kRoadPiece;t<len;t+=gen::kRoadPiece) {
                if (!v.over(start+t)) continue;
                const auto cell=[&](double u) {
                    const auto p=a+axis*std::min(len,u);
                    return grid::cellAt(p.x,p.y);
                };
                const auto before=cell(t-.5*gen::kRoadPiece),after=cell(t+.5*gen::kRoadPiece);
                if (before==after) continue;
                const auto p=a+axis*t;
                CAPTURE(v.road); CAPTURE(p.x); CAPTURE(p.y);
                double lo=1.e6,hi=-1.e6;
                for (auto owner:{before,after}) for (int lod:{0,1,2}) {
                    std::vector<Vertex> deck;
                    gen::addRoads(deck,plan,owner,lod,false);
                    const auto q=p-grid::cellOrigin(owner);
                    double y=-1.e6;
                    for (const auto& vert:deck)
                        if (vert.material==std::uint32_t(Material::Asphalt) &&
                            glm::distance(q,glm::dvec2(vert.pos.x,vert.pos.z))<.001)
                            y=std::max(y,double(vert.pos.y));
                    REQUIRE(y>r.gradeAt(start+t)-.001);
                    lo=std::min(lo,y); hi=std::max(hi,y);

                    const double u=owner==before ? t-4. : t+4.;
                    if (u>=len || !v.over(start+u)) continue;
                    std::vector<Vertex> ground;
                    gen::addTerrain(ground,plan.island(),owner,lod);
                    if (ground.empty()) continue;
                    for (double offset:{-.28,0.,.28}) {
                        const auto point=a+axis*u+glm::dvec2(-axis.y,axis.x)*(r.width*offset);
                        if (grid::cellAt(point.x,point.y)!=owner) continue;
                        const auto at=point-grid::cellOrigin(owner);
                        const auto surface=top(deck,Material::Asphalt,at);
                        REQUIRE(surface>-1.e5);
                        CHECK(top(ground,Material::Ground,at)<surface);
                        ++lanes;
                    }
                }
                CHECK(hi-lo<.001);
                if (++seams==8) {
                    CHECK(lanes>=24);
                    return;
                }
            }
        }
    }
    CHECK(seams>=4);
    CHECK(lanes>=12);
}

TEST_CASE("road cover: high valley spans cannot stretch sign posts or their colliders down to the valley floor") {
    const auto& plan=plan42();
    for (auto p:{glm::dvec2(-958827.4,298187.95),glm::dvec2(-958607.33,298013.9),glm::dvec2(0.)}) {
        const auto cell=grid::cellAt(p.x,p.y);
        const auto signs=gen::signSpots(plan,cell);
        if (p==glm::dvec2(0.)) REQUIRE_FALSE(signs.empty());
        const auto colliders=gen::cellColliders(plan,cell);
        for (const auto& sign:signs) CHECK(sign.postTop()-sign.postBottom()<5.2f);
        for (const auto& box:colliders.boxes)
            if (box.half.x==gen::kSignPostHalfWidth && box.half.z==gen::kSignPostHalfWidth)
                CHECK(2.f*box.half.y<5.2f);
    }
}

TEST_CASE("planting along an intercity road matches the unclipped segment test") {
    const glm::dvec2 origin(-1820672.,2556672.);
    gen::PlantRoads lanes(origin);
    town::Road trunk,loop,away;
    for (int i=-450;i<=450;++i) {
        const double run=i*128.;
        trunk.pts.push_back(origin+glm::dvec2(run,12.+.3*run));
        loop.pts.push_back(origin+glm::dvec2(190.+.3*run,run));
        away.pts.push_back(origin+glm::dvec2(run,-600.));
    }
    loop.pts.push_back(origin+glm::dvec2(14.,21.));
    for (const auto* road:{&trunk,&loop,&away}) {
        for (int z=-3;z<=11;++z) for (int x=-3;x<=11;++x) {
            const auto p=origin+glm::dvec2(x,z)*31.;
            double nearest=1.e10;
            for (std::size_t k=1;k<road->pts.size();++k)
                nearest=std::min(nearest,town::segmentDistance(p,road->pts[k-1],road->pts[k]));
            for (double r:{1.,7.,35.,120.,620.})
                CHECK(lanes.blocked(*road,p,r)==(nearest<road->halfCorridor()+r));
        }
    }
}
