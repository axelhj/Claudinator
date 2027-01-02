#include "gen/city_meadow.hpp"
#include "gen/city_ground.hpp"
#include "gen/cell.hpp"
#include "gen/terrain_mesh.hpp"
#include "gen/vegetation.hpp"
#include "mesh_checks.hpp"
#include "gen/parking_lots.hpp"
#include "gen/road_parts.hpp"
#include "parking_sites.hpp"
#include "shared_plan.hpp"
#include "physics.hpp"
#include "province_survey.hpp"
#include "road_surface.hpp"

#include <doctest.h>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <future>
#include <set>

#include "greenway_checks.hpp"

namespace {
void checkParking(const town::Plan& plan,grid::CellCoord cell,const gen::greenway::Park& park) {
    const auto& lot=*park.parking;
    const auto origin=grid::cellOrigin(cell);
    const auto local=lot.centre-origin;
    CHECK(lot.parking==town::ParkingUse::Surface);
    CHECK(park.paved(lot.centre));
    CHECK_FALSE(plan.waterReserved(lot.centre,18.));
    const auto entry=lot.centre+lot.front*park.apron;
    CHECK(park.driveway(entry));
    CHECK(park.apron>lot.size.y*.5+2.);
    bool connected=false;
    for (const auto& ref:plan.roadsNear(cell).roads) {
        const auto& road=*ref.road;
        for (std::size_t k=1;k<road.pts.size();++k) {
            connected|=town::segmentDistance(entry,road.pts[k-1],road.pts[k])<road.width*.5;
            if (road.deadEnd && k+1==road.pts.size())
                connected|=glm::distance(entry,road.pts.back())<gen::roadparts::bulbRadius(road);
        }
    }
    CHECK(connected);
    CHECK(std::any_of(park.paths.begin(),park.paths.end(),[&](const auto& w) {
        return w.sidewalk && glm::distance(w.to,entry)<70.;
    }));
    for (int i=0;i<20;++i) {
        const auto p=glm::mix(lot.centre,entry,i*.05);
        CHECK(park.driveway(p));
        for (const auto& w:park.paths)
            CHECK(town::segmentDistance(p,w.from,w.to)>gen::greenway::half);
    }
    for (auto id:plan.waterfronts().in(cell))
        if (const auto* walk=plan.waterfronts().find(plan,id)) CHECK(walk->clearOfGates(lot.centre,22.));

    const auto half=town::parkingHalf(lot);
    gen::CellColliders physics{};
    physics.cell=cell;
    gen::parkingColliders(physics,plan);
    CHECK(std::any_of(physics.boxes.begin(),physics.boxes.end(),[&](const auto& b) {
        return glm::length(glm::dvec2(b.centre.x,b.centre.z)-local)<.01 &&
               glm::length(glm::dvec2(b.half.x,b.half.z)-half)<.01;
    }));
    CHECK(std::any_of(physics.triangles.begin(),physics.triangles.end(),[&](const auto& v) {
        return std::abs(glm::length(origin+glm::dvec2(v.x,v.z)-entry)-3.85)<.01;
    }));
    std::vector<gen::Plant> cars;
    gen::lotCars(cars,plan,cell);
    CHECK(std::any_of(cars.begin(),cars.end(),[&](const auto& car) {
        const auto d=glm::dvec2(car.pos.x,car.pos.z)-local;
        return std::abs(glm::dot(d,lot.right()))<half.x && std::abs(glm::dot(d,lot.front))<half.y;
    }));
}

// Inspect the actual triangles sent to the ground shader. A turf
// patch can share a quad with a sidewalk but never grow through it.
void clearPaving(const town::Plan& plan,const gen::greenway::Walk& gate) {
    const auto c=grid::cellAt(gate.to.x,gate.to.y);
    const auto park=gen::greenway::survey(plan,c);
    const gen::CityGround city(plan,c);
    std::vector<Vertex> ground;
    gen::TerrainSurface mesh(ground,gen::terrainQuads(0),grid::kCellSize);
    gen::addTerrain(ground,plan.island(),c,0,&city,&mesh);
    const auto coverage=[&](glm::dvec2 local) {
        const auto v=local/mesh.step;
        if (v.x<0. || v.y<0. || v.x>=mesh.n || v.y>=mesh.n) return 0.f;
        const int x=int(v.x),z=int(v.y);
        const auto k=mesh.quadOffsets[z*mesh.n+x];
        const float u=float(v.x-x),w=float(v.y-z);
        const auto a=ground[k].uv.y,b=ground[k+1].uv.y,d=ground[k+2].uv.y,h=ground[k+5].uv.y;
        return u+w<=1.f ? a*(1-u-w)+b*w+d*u : b*(1-u)+d*(1-w)+h*(u+w-1);
    };
    const auto plants=gen::plantCell(plan,c,0);
    int grass=0,blocked=0;
    float maximum=0.f;
    for (const auto& g:plants.groups) if (gen::isGrass(g.model)) {
        for (auto k=g.first;k<g.first+g.count;++k) {
            const auto v=plants.data[k].pos;
            const auto p=glm::dvec2(v.x,v.z);
            ++grass;
            if (park.paved(park.origin+p,1.2)) ++blocked;
            maximum=std::max(maximum,coverage(p));
            for (const auto offset:{glm::dvec2(1.,0.),{0.,1.},{.707,.707},{.707,-.707}})
                maximum=std::max({maximum,coverage(p+offset),coverage(p-offset)});
        }
    }
    CAPTURE(grass); CAPTURE(maximum); CAPTURE(blocked);
    CHECK(grass>50);
    CHECK(blocked==0);
    CHECK(maximum<.42f);
    if (std::getenv("TOWN_MEADOW_SURVEY"))
        MESSAGE("Inspected ",grass," tufts around a sidewalk and park. Peak paving weight ",maximum);
}

void kerb(phys::World& world,gen::TerrainProbe& floor,const gen::greenway::Walk& w) {
    const auto dir=glm::normalize(w.to-w.from);
    const glm::dvec2 side(-dir.y,dir.x);
    for (double offset:{-.72,.72}) {
        const auto p=w.to-dir*3.2+side*offset;
        const auto y=floor.height(p);
        CHECK(world.groundBelow(p.x,p.y,y+1.6,y-1.)>y+.8);
    }
    for (double offset:{-1.,0.,1.}) {
        double previous=0.;
        for (int k=-55;k<=4;++k) {
            const auto p=w.to+dir*(.1*k)+offset*side;
            const auto h=floor.height(p);
            const auto y=world.groundBelow(p.x,p.y,h+1.65,h-1.6);
            CAPTURE(p.x); CAPTURE(p.y); CAPTURE(y); CAPTURE(previous); CAPTURE(k);
            if (k>-55) CHECK(std::abs(y-previous)<.08);
            previous=y;
        }
    }
}

void sweep(const town::Plan& plan,grid::CellCoord at,const std::vector<gen::greenway::Walk>& paths) {
    phys::World world;
    for (int j=-2;j<=2;++j) for (int i=-2;i<=2;++i)
        world.addStatic(gen::cellColliders(plan,{at.x+i,at.z+j}));
    const auto loaded=[&](glm::dvec2 p) {
        const auto c=grid::cellAt(p.x,p.y);
        return std::abs(c.x-at.x)<=2 && std::abs(c.z-at.z)<=2;
    };
    int links=0,casts=0,blocked=0;
    gen::TerrainProbe floor(plan.island());
    for (const auto& w:paths) {
        if (!loaded(w.from) || !loaded(w.to)) continue;
        ++links;
        const auto dir=glm::normalize(w.to-w.from);
        const glm::dvec2 side(-dir.y,dir.x);
        const auto distance=glm::distance(w.from,w.to);
        const int steps=int(std::ceil(distance/2.5));
        if (w.sidewalk) kerb(world,floor,w);
        for (double offset:{-1.11,0.,1.11}) for (int k=0;k<steps;++k) {
            const auto p=glm::mix(w.from,w.to,double(k)/steps)+offset*(w.sidewalk ? 1.29 : 1.)*side;
            const auto h=floor.height(p);
            const auto run=float(distance/steps);
            const auto free=world.sphereCast({p.x,h+.99,p.y},{dir.x,0.f,dir.y},run,.43f);
            const auto y=world.groundBelow(p.x,p.y,h+1.65,h-1.6);
            ++casts;
            const auto tolerance=w.sidewalk && distance*(steps-k)/steps<=5. ? .56 : .08;
            if (free<run-.01f || std::abs(y-h)>tolerance) {
                if (blocked++<8) {
                    CAPTURE(p.x); CAPTURE(p.y); CAPTURE(h); CAPTURE(y);
                    CAPTURE(offset); CAPTURE(k); CAPTURE(run); CAPTURE(free);
                    CHECK(free>=run-.01f);
                    CHECK(std::abs(y-h)<tolerance);
                }
            }
        }
    }
    MESSAGE("Jolt checked ",casts," sections of ",links," gravel paths, ",blocked," obstructions");
    CHECK(blocked==0);
}
} // namespace

TEST_CASE("greenways: gravel paths and hardwood groves fill open Midtown seams" * doctest::test_suite("full")) {
    const auto p=glm::dvec2(-3859840.,4032640.);
    const auto frame=town::province::around(town::planet(42)[0],p);
    const town::Plan plan(frame);
    const auto cell=grid::cellAt(p.x,p.y);
    int trees=0,joints=0,hedges=0,gates=0,lots=0;
    double metres=0.;
    std::set<std::uint64_t> ids;
    std::vector<gen::greenway::Walk> crossing,probe;
    double elapsed=0.,repeat=0.,longest=0.;
    std::optional<gen::greenway::Walk> main,gate;
    const auto survey=std::getenv("TOWN_MEADOW_SURVEY")!=nullptr;
    for (int j=-2;j<=2;++j) for (int i=-2;i<=2;++i) {
        const grid::CellCoord c{cell.x+i,cell.z+j};
        const auto origin=grid::cellOrigin(c);
        std::vector<gen::Plant> plants;
        if (survey) {
            (void)plan.roadsNear(c,114.);
            for (int dz=-1;dz<=1;++dz) for (int dx=-1;dx<=1;++dx)
                (void)plan.plotsAt({c.x+dx,c.z+dz});
        }
        const auto start=std::chrono::steady_clock::now();
        const auto park=gen::greenway::survey(plan,c,&plants);
        elapsed+=std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();
        const auto again=std::chrono::steady_clock::now();
        auto twin=gen::greenway::survey(plan,c);
        repeat+=std::chrono::duration<double>(std::chrono::steady_clock::now()-again).count();
        REQUIRE(twin.paths.size()==park.paths.size());
        REQUIRE(twin.parking.has_value()==park.parking.has_value());
        if (park.parking) {
            ++lots;
            CHECK(twin.parking->centre==park.parking->centre);
            checkParking(plan,c,park);
        }
        std::vector<gen::Plant> far;
        gen::greenway::survey(plan,c,&far,2);
        std::size_t cursor=0;
        for (const auto& t:plants) if (gen::hasImpostor(t.model)) {
            REQUIRE(cursor<far.size());
            const auto& other=far[cursor++];
            CHECK(other.model==t.model);
            CHECK(other.pos==t.pos);
            CHECK(other.scale==t.scale);
            CHECK(other.yaw==t.yaw);
        }
        CHECK(cursor==far.size());
        for (std::size_t k=0;k<twin.paths.size();++k) CHECK(twin.paths[k].id==park.paths[k].id);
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
            if (!w.sidewalk && length>longest) { longest=length; main=w; }
            gates+=w.sidewalk;
            if (w.sidewalk && !gate) gate=w;
            if (!ids.insert(w.id).second) ++joints;
            else {
                metres+=length;
                if (a!=b) crossing.push_back(w);
                if (survey) probe.push_back(w);
            }
            const auto roads=plan.roadsNear(c,114.);
            bool sidewalk=false;
            for (double t:{0.,.25,.5,.75,1.}) {
                const auto q=glm::mix(w.from,w.to,t);
                CHECK(park.paved(q));
                CHECK_FALSE(plan.waterReserved(q,2.));
                for (const auto& street:roads.roads) {
                    const auto& road=*street.road;
                    double gap=999.;
                    for (std::size_t k=1;k<road.pts.size();++k)
                        gap=std::min(gap,town::segmentDistance(q,road.pts[k-1],road.pts[k]));
                    if (w.sidewalk) {
                        CHECK(gap>road.width*.5+1.54);
                        if (t==1. && road.sidewalk>=gen::greenway::sidewalkWidth) {
                            if (gap<=road.halfCorridor()) sidewalk=true;
                            if (road.deadEnd && !road.pts.empty()) {
                                const auto outer=gen::roadparts::bulbRadius(road)+road.sidewalk;
                                if (std::abs(glm::distance(q,road.pts.back())-(outer-.21))<.01) sidewalk=true;
                            }
                        }
                    } else CHECK(gap>road.halfCorridor()+gen::greenway::half);
                }
            }
            if (w.sidewalk) CHECK(sidewalk);
        }
        if (survey) std::printf("STUDY %d %d links %zu plants %zu hedges %zu\n",
                                i,j,park.paths.size(),plants.size(),fences.size());
    }
    MESSAGE("Across 25 Midtown cells, ",ids.size()," paths including ",gates," sidewalk links, ",trees," trees, ",hedges,
            " hedge panels, ",joints," seam observations, survey ",elapsed*40.," ms per cell, repeat ",repeat*40.," ms");
    for (const auto& w:crossing) for (auto v:{w.from,w.to}) {
        const auto other=gen::greenway::survey(plan,grid::cellAt(v.x,v.y));
        const auto same=[&](const auto& link) { return link.id==w.id && link.from==w.from && link.to==w.to; };
        CHECK(std::any_of(other.paths.begin(),other.paths.end(),same));
    }
    if (survey) sweep(plan,cell,probe);
    // The old lattice put over 10 km of gravel in this 1.28 km square.
    CHECK(metres>850.);
    CHECK(metres<4000.);
    CHECK(lots>0);
    CHECK(lots<6);
    CHECK(trees>90);
    CHECK(hedges>0);
    REQUIRE(gates>=2);
    clearPaving(plan,*gate);
    if (!survey) {
        phys::World world;
        gen::TerrainProbe floor(plan.island());
        const auto lo=grid::cellAt(gate->to.x-17.,gate->to.y-17.);
        const auto hi=grid::cellAt(gate->to.x+17.,gate->to.y+17.);
        for (int j=lo.z;j<=hi.z;++j) for (int i=lo.x;i<=hi.x;++i)
            world.addStatic(gen::cellColliders(plan,{i,j}));
        kerb(world,floor,*gate);
    }
    CHECK(joints>0);
    checkFootbridge(plan,{-15087,15732},false);
    // This isolated road has no pavement available on either side.
    CHECK_FALSE(gen::greenway::survey(plan,{-15079,15762}).bridge);
    checkFootbridge(plan,{-15069,15741},false,true);
    const auto split=gen::greenway::survey(plan,{-15093,15755});
    REQUIRE(split.crossings.size()==1);
    checkParkExits(plan,split.crossings.front());
    checkGarden(plan,{-3859537.5,4029505.5});
    REQUIRE(main);
    const auto w=*main;
    const auto c=grid::cellAt(w.from.x,w.from.y),d=grid::cellAt(w.to.x,w.to.y);
    // Geometry workers and collider jobs may request the same corner,
    // with an unrelated cell wrapping through its cache slot in between.
    const auto resample=[&](grid::CellCoord at) {
        std::vector<gen::Plant> plants;
        const auto park=gen::greenway::survey(plan,at,&plants);
        std::vector<std::uint64_t> marks;
        for (const auto& path:park.paths) marks.push_back(path.id);
        for (const auto& tree:plants)
            marks.push_back(grid::pack(int(tree.pos.x*32),int(tree.pos.z*32)));
        return marks;
    };
    const grid::CellCoord alias{c.x+16,c.z};
    const auto stable=resample(c),remote=resample(alias);
    REQUIRE(!stable.empty());
    auto worker=std::async(std::launch::async,[&] { return resample(c); });
    CHECK(resample(alias)==remote);
    CHECK(worker.get()==stable);
    CHECK(resample(c)==stable);
    const auto direction=glm::normalize(w.to-w.from);
    const glm::dvec2 side(-direction.y,direction.x);
    phys::World world;
    for (int x=std::min(c.x,d.x);x<=std::max(c.x,d.x);++x)
        for (int z=std::min(c.z,d.z);z<=std::max(c.z,d.z);++z)
            world.addStatic(gen::cellColliders(plan,{x,z}));
    for (int lod=0;lod<3;++lod) {
        const auto park=gen::greenway::survey(plan,c);
        std::vector<Vertex> ground,path;
        gen::TerrainSurface terrain(ground,gen::terrainQuads(lod),grid::kCellSize);
        gen::addTerrain(ground,plan.island(),c,lod,nullptr,&terrain);
        park.mesh(path,terrain,lod);
        mesh_checks::checkValid(path,.955f);
        const auto origin=grid::cellOrigin(c);
        for (const auto& vert:path) {
            const auto v=origin+glm::dvec2(vert.pos.x,vert.pos.z);
            CHECK(park.paved(v,.20));
        }
    }
    std::shared_ptr<town::DrivePaving> surface;
    for (double across:{-1.,0.,1.}) {
        for (int k=0;k<110;++k) {
            const auto q=glm::mix(w.from,w.to,double(k)/109.)+side*across;
            const auto h=plan.island().ground(q);
            CHECK_FALSE(town::pavedForDriving(plan,{q.x,h,q.y},&surface));
            CHECK(std::abs(world.groundBelow(q.x,q.y,h+1.5,h-2.)-h)<.18);
        }
    }
}

TEST_CASE("greenways: rail crossings have walks to both streets" * doctest::test_suite("full")) {
    const grid::CellCoord cell{-8272,18506};
    const town::Plan plan(town::province::around(town::planet(25)[0],grid::cellOrigin(cell)+128.));
    checkFootbridge(plan,cell,true);
}

TEST_CASE("greenways: park ponds range from small pools to lakes and share clearings with boardwalks") {
    const auto& plan=plan42();
    const auto ponds=plan.island().ponds().all();
    int small=0,large=0,clusters=0,walks=0;
    for (const auto& park:plan.parks()) {
        std::vector<const terrain::Pond*> group;
        for (const auto& lake:ponds) {
            if (park.coverage(lake.centre)<.5f) continue;
            for (const auto* other:group)
                CHECK(glm::distance(other->centre,lake.centre)>lake.reach()+other->reach());
            group.push_back(&lake);
            small+=lake.half.x<30.;
            large+=lake.half.x>=80.;
        }
        if (group.size()<2) continue;
        ++clusters;
        for (const auto* lake:group) {
            const auto c=grid::cellAt(lake->centre.x,lake->centre.y);
            for (auto id:plan.waterfronts().in(c)) {
                const auto* walk=plan.waterfronts().find(plan,id);
                if (walk && &ponds[walk->pond]==lake && !walk->entrances.empty()) ++walks;
            }
        }
    }
    CHECK(small>20);
    CHECK(large>10);
    CHECK(clusters>30);
    CHECK(walks>0);
}
