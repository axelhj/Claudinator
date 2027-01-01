#include "gen/boardwalk.hpp"
#include "gen/stop_clearance.hpp"
#include "start_region.hpp"
#include "seafront.hpp"
#include "map_population.hpp"
#include "gen/pond_surface.hpp"
#include <set>
#include "mesh_checks.hpp"
#include "pond_view.hpp"
#include "player.hpp"
#include "shared_plan.hpp"
#include "crowd/sidewalks.hpp"
#include "gen/colliders.hpp"

#include <doctest.h>
#include <algorithm>

TEST_CASE("waterfront: closed circuits lead to roads, with multiple urban approaches" * doctest::test_suite("full")) {
    const auto& plan=plan42();
    const auto& walks=plan.waterfronts();
    unsigned urban=0,country=0,multiple=0,canals=0,dams=0,park=0,sidewalk=0;
    for (unsigned id=0;id<walks.size();++id) {
        const auto* path=walks.find(plan,id);
        if (!path) continue;
        const auto& site=*path;
        const auto& lake=plan.island().ponds().all()[site.pond];
        CAPTURE(lake.centre.x);
        CAPTURE(lake.centre.y);
        if (lake.urban) ++urban; else ++country;
        park+=plan.parkCoverage(lake.centre)>.5;
        canals+=lake.rim==terrain::Pond::Rim::Canal;
        dams+=lake.rim==terrain::Pond::Rim::Dam;
        REQUIRE_FALSE(site.entrances.empty());
        multiple+=site.entrances.size()>1;
        CHECK(site.height>lake.surface);
        REQUIRE(site.ring.size()>=48);
        auto prev=site.ring.back();
        for (const auto& q:site.ring) {
            CHECK(std::abs(lake.bank(q.edge(.78)))<.001);
            CHECK(glm::length(q.at-prev.at)<6.);
            CHECK(glm::dot(q.at-prev.at,q.edge(-site.width)-prev.edge(-site.width))>0.);
            CHECK(plan.island().ground(q.at)<site.height);
            prev=q;
        }
        for (const auto& gate:site.entrances) {
            const auto p=gate.end;
            const auto roads=plan.roadsNear(p-34.,p+34.);
            bool reaches=false;
            for (const auto& ref:roads.roads) {
                const auto& r=*ref.road;
                if (r.highwayRoute() || r.slip) continue;
                for (std::size_t k=1;k<r.pts.size();++k) {
                    const double d=town::segmentDistance(p,r.pts[k-1],r.pts[k]);
                    if (std::abs(d-r.width*.5-std::max(.35,r.sidewalk*.5))<.01) reaches=true;
                }
            }
            CHECK(reaches);
            sidewalk+=gate.sidewalk;
        }
        if (lake.urban) CHECK(site.bays.size()>=2);
        for (const auto& bay:site.bays) CHECK(site.clearOfGates(site.ring[bay.station].at,7.99));
    }
    MESSAGE(plan.parks().size()," parks, ",urban," city circuits (",park," in parks), ",country,
        " rural, ",multiple," multiple gates, ",sidewalk," sidewalk gates, ",canals," canals, ",dams," dams");
    const auto total=plan.island().ponds().all().size();
    MESSAGE((urban+country)," boardwalks around ",total," lakes and ponds");
    CHECK((urban+country)*10<total);
    CHECK(urban>20);
    CHECK(park>5);
    CHECK(country>5);
    CHECK(canals>0);
    CHECK(dams>0);
    CHECK(multiple>10);
    CHECK(sidewalk>15);
}

TEST_CASE("waterfront: walk from the street around a complete lake and leave by another gate" * doctest::test_suite("full")) {
    const auto& plan=plan42();
    const auto* site=views::featuredWalk(plan,"boardwalk");
    REQUIRE(site);
    REQUIRE(site->entrances.size()>=2);
    const auto& lake=plan.island().ponds().all()[site->pond];
    const auto& ring=site->ring;
    const auto entry=site->entrances[0],exit=site->entrances[1];
    const auto p=lake.centre;
    MESSAGE("Seed 42 featured loop x=",p.x,", z=",p.y," deck ",site->height," m, ",site->entrances.size()," entrances");
    const auto roads=plan.roadsNear(p-850.,p+850.);
    const auto g=crowd::buildSidewalks(plan,&roads);
    int arcs=0,exits=0,entries=0;
    for (const int id:g.waterfront) {
        const auto& arc=g.lanes[id];
        if (glm::length(arc.pts.front()-p)>lake.reach()) continue;
        ++arcs;
        REQUIRE_FALSE(arc.next.empty());
        const auto h=g.height(id,arc.pts.front());
        REQUIRE(h);
        CHECK(*h==doctest::Approx(site->height));
        for (const int next:arc.next) {
            const auto& link=g.lanes[next];
            REQUIRE(link.link);
            const auto& dest=g.lanes[link.next.at(0)];
            CHECK(glm::length(link.pts.front()-arc.pts.back())<.01);
            CHECK(glm::length(link.pts.back()-dest.pts.front())<.01);
            if (dest.deckHeight==0.f) ++exits;
        }
    }
    for (const auto& lane:g.lanes) {
        if (lane.link || lane.deckHeight>0.f || glm::length(lane.pts.back()-p)>lake.reach()) continue;
        for (const int next:lane.next)
            if (g.lanes[g.lanes[next].next.at(0)].deckHeight>0.f) ++entries;
    }
    CHECK(arcs>=4);
    CHECK(entries>=2);
    CHECK(exits>=2);
    auto low=p-lake.reach(),high=p+lake.reach();
    for (const auto& gate:{entry,exit}) {
        low=glm::min(low,gate.end-5.);
        high=glm::max(high,gate.end+5.);
    }
    phys::World world;
    const auto lo=grid::cellAt(low.x,low.y),hi=grid::cellAt(high.x,high.y);
    for (int z=lo.z;z<=hi.z;++z) for (int x=lo.x;x<=hi.x;++x)
        world.addStatic(gen::cellColliders(plan,{x,z}));
    const auto from=entry.end;
    const float ground=float(plan.island().ground(from));
    phys::Player walker(world,{from.x,world.groundBelow(from.x,from.y,ground+3,ground-3)+.05,from.y});
    const auto step=[&](glm::dvec2 target) {
        const auto feet=walker.position();
        const auto delta=target-glm::dvec2(feet.x,feet.z);
        walker.step({.move=glm::vec2(delta/std::max(.75,glm::length(delta)))},phys::World::kStep,lake.surface);
        world.step();
        return glm::length(delta);
    };
    const auto walk=[&](glm::dvec2 to) {
        double left=step(to);
        const int timeout=int(left*25)+100;
        for (int i=0;i<timeout && left>.36;++i) left=step(to);
        CAPTURE(to.x);
        CAPTURE(to.y);
        CAPTURE(walker.position().y);
        REQUIRE(left<.45);
        REQUIRE_FALSE(walker.swimming());
    };
    const unsigned n=unsigned(ring.size());
    for (unsigned k=0;k<=n+(exit.station+n-entry.station)%n;++k) {
        walk(ring[(entry.station+k)%n].at);
        CHECK(std::abs(walker.position().y-site->height)<.19);
    }
    walk(exit.end);
}

TEST_CASE("waterfront: the lake, quay and dam retain their decks at every detail level" * doctest::test_suite("full")) {
    const auto& plan=plan42();
    for (const auto* name:{"boardwalk","boardwalk-canal","boardwalk-dam"}) {
        CAPTURE(std::string(name));
        const auto* site=views::featuredWalk(plan,name);
        REQUIRE(site);
        const auto& lake=plan.island().ponds().all()[site->pond];
        const auto p=lake.centre;
        const double r=lake.reach();
        const auto lo=grid::cellAt(p.x-r,p.y-r),hi=grid::cellAt(p.x+r,p.y+r);
        for (int lod=0;lod<3;++lod) {
            CAPTURE(lod);
            std::size_t top=0;
            for (int z=lo.z;z<=hi.z;++z) for (int x=lo.x;x<=hi.x;++x) {
                std::vector<Vertex> mesh;
                const gen::TerrainSurface empty(mesh,1,grid::kCellSize);
                gen::addBoardwalks(mesh,plan,{x,z},lod,empty);
                if (mesh.empty()) continue;
                mesh_checks::checkValid(mesh,.86f);
                for (const auto& v:mesh)
                    if (v.normal.y>.99f && v.pos.y==site->height) ++top;
            }
            CHECK(top>=site->ring.size()*6);
        }
    }
}

TEST_CASE("pond margins prefer calm natural banks and keep stable ownership across cell seams") {
    terrain::Pond pond;
    pond.centre={256.,256.};
    pond.half={206.,129.};
    pond.axis={.8,.6};
    pond.depth=7.5f;
    pond.surface=97.f;
    pond.bend=.095;
    pond.scallop=-.032;
    using Sites=std::set<std::tuple<double,double,bool>>;
    const auto sites=[&](int seed,bool reverse) {
        Sites found;
        std::vector<Vertex> v;
        MeshBuilder m(v);
        for (int i=0;i<4;++i) {
            const int k=reverse ? 3-i : i;
            const grid::CellCoord cell{k%2,k/2};
            gen::margin::patches(pond,seed,cell,[&](auto p,bool pads,Rng& r) {
                CHECK(grid::cellAt(p.x,p.y)==cell);
                const auto bank=pond.bank(p);
                CHECK(std::abs(bank)<=5.81);
                if (pads) {
                    CHECK(bank<-.42);
                    const auto q=p-grid::cellOrigin(cell);
                    gen::margin::lily(m,{float(q.x),pond.surface+.022f,float(q.y)},r);
                }
                CHECK(found.emplace(p.x,p.y,pads).second);
            });
        }
        if (!v.empty()) {
            mesh_checks::checkValid(v,.75f);
            for (const auto& vert:v) {
                CHECK(vert.pos.y>pond.surface);
                CHECK(vert.pos.y<pond.surface+.16f);
            }
        }
        return found;
    };
    const auto samples=sites(42,false);
    CHECK(samples.size()>100);
    CHECK(samples==sites(42,true));
    CHECK(samples!=sites(50,false));
    CHECK(std::any_of(samples.begin(),samples.end(),[](auto p){return std::get<2>(p);}));
    pond.rim=terrain::Pond::Rim::Canal;
    CHECK(sites(42,false).empty());
    pond.rim=terrain::Pond::Rim::Natural;
    pond.urban=true;
    CHECK(sites(42,false).empty());
}

TEST_CASE("pond soundings trace the non-linear basin to both sides of each streaming seam") {
    terrain::Pond lake;
    lake.centre={247.,259.};
    lake.half={216.,132.};
    lake.axis={.6,-.8};
    lake.depth=12.f;
    lake.surface=85.f;
    lake.bend=.09;
    lake.scallop=-.035;
    lake.blend=30.;
    const terrain::Ponds ponds({lake});
    int near=0,deep=0,mid=0;
    for (int i=0;i<4;++i) {
        const auto origin=grid::cellOrigin({i%2,i/2});
        std::vector<Vertex> v;
        gen::addPondSurface(v,ponds,origin,grid::kCellSize);
        mesh_checks::checkValid(v);
        for (const auto& point:v) {
            const auto p=origin+glm::dvec2(point.pos.x,point.pos.z);
            CHECK(std::abs(point.uv.x-lake.depthAt(lake.bank(p)))<.00015);
            CHECK(point.pos.y==lake.surface);
            near+=point.uv.x>0.f && point.uv.x<2.f;
            mid+=point.uv.x>3.f && point.uv.x<8.f;
            deep+=point.uv.x>10.f;
        }
    }
    CHECK(near>72);
    CHECK(mid>72);
    CHECK(deep>72);
}

TEST_CASE("waterfront: the coastal city has a raised pedestrian deck with two beach ramps") {
    auto frame=town::startRegion(42,0,town::province::Key(-24,5));
    frame.neighbours=0;
    const auto& plan=planOf(frame);
    const auto& walks=plan.waterfronts();
    unsigned checked=0;
    for (unsigned id=0;id<walks.size();++id) if (const auto* w=walks.ocean(id);w && !w->boulevard()) {
        ++checked;
        CHECK_FALSE(walks.find(plan,id));
        const auto& land=plan.island();
        REQUIRE(w->ring.size()>=17);
        const auto mid=w->ring[w->ring.size()/2];
        const auto stop=std::find_if(plan.stops().begin(),plan.stops().end(),[&](const auto& s){
            return glm::distance(mid.at,s.centre)<65.;
        });
        REQUIRE(stop!=plan.stops().end());
        CHECK(plan.roads().roads[stop->road].seafront);
        CHECK(plan.roadHasAccess(stop->road));
        CHECK(gen::stopClear(plan,*stop,grid::cellAt(stop->centre.x,stop->centre.y)));
        for (unsigned i=0;i<w->ring.size();++i) {
            const auto pt=w->ring[i].at;
            const auto height=town::seafrontHeight(land,*w,i);
            const auto ids=walks.in(grid::cellAt(pt.x,pt.y));
            CHECK(std::find(ids.begin(),ids.end(),id)!=ids.end());
            CHECK(land.shore(pt)>0.);
            if (i==0 || i+1==w->ring.size()) CHECK(height<=land.ground(pt)+.1);
            if (i>=5 && i+5<w->ring.size()) CHECK(height>land.ground(pt)+.45);
            if (i) CHECK(std::abs(height-town::seafrontHeight(land,*w,i-1))<1.6f);
        }
    }
    CHECK(checked>0);
    const auto base=town::province::terrainBase(frame);
    CHECK(town::province::mapPopulation(base,{},1400000)==3000000);
    CHECK(town::province::mapPopulation(base,{},4200)==4200);
}

TEST_CASE("waterfront: farm drives respect the reserved beach parking lot") {
    auto frame=town::startRegion(42,0,town::province::Key(21,13));
    frame.neighbours=0;
    const auto& plan=planOf(frame);
    const auto& walks=plan.waterfronts();
    unsigned checked=0;
    for (unsigned id=0;id<walks.size();++id) {
        const auto* walk=walks.ocean(id);
        if (!walk || walk->boulevard()) continue;
        const auto p=walk->ring[walk->ring.size()/2].edge(town::kBeachStopOffset);
        CHECK(plan.trackDistance(p,60.)>53.);
        CHECK(std::any_of(plan.stops().begin(),plan.stops().end(),[&](const auto& s){
            return glm::distance(s.centre,p)<.01 && gen::stopClear(plan,s,grid::cellAt(p.x,p.y));
        }));
        ++checked;
    }
    REQUIRE(checked>0);
}

TEST_CASE("waterfront: the town road and raised promenade share an accessible beach frontage") {
    auto frame=town::startRegion(42,0,town::province::Key(-27,35));
    frame.neighbours=0;
    const auto& plan=planOf(frame);
    const auto& paths=plan.waterfronts();
    unsigned checked=0;
    for (unsigned id=0;id<paths.size();++id) {
        const auto* walk=paths.ocean(id);
        if (!walk || !walk->boulevard()) continue;
        ++checked;
        CHECK(walk->width*2.==15.);
        const auto& mid=walk->ring[walk->ring.size()/2];
        const auto& roads=plan.roads().roads;
        const auto street=std::find_if(roads.begin(),roads.end(),[&](const auto& r) {
            return r.seafront && town::segmentDistance(mid.edge(13.),r.pts.front(),r.pts.back())<.01;
        });
        REQUIRE(street!=roads.end());
        CHECK(plan.roadHasAccess(std::size_t(street-roads.begin())));
        CHECK(street->width==7.);
        CHECK(street->halfCorridor()+walk->width==13.);
        CHECK(std::count_if(plan.plots().begin(),plan.plots().end(),[&](const auto& plot){
            return glm::distance(mid.at,plot.centre)<145. && plot.rowFloors;
        })>=6);
        for (const auto& s:walk->ring) {
            CHECK(walk->height-plan.island().ground(s.edge(-walk->width))>2.);
            CHECK(std::abs(walk->height-plan.island().ground(s.edge(13.)))<.25);
        }
        const auto cell=grid::cellAt(mid.at.x,mid.at.y);
        for (int lod=0;lod<4;++lod) {
            std::vector<Vertex> mesh;
            const gen::TerrainSurface empty(mesh,1,grid::kCellSize);
            gen::addBoardwalks(mesh,plan,cell,lod%3,empty,lod==3);
            REQUIRE(!mesh.empty());
            mesh_checks::checkValid(mesh,.86f);
        }
    }
    REQUIRE(checked>0);
}

TEST_CASE("waterfront: a major city can put its central streets on the sand and keep an outer walk") {
    auto frame=town::startRegion(42,0,town::province::Key(-21,-26));
    frame.neighbours=0;
    const auto& plan=planOf(frame);
    const auto& towns=plan.towns();
    const auto city=std::find_if(towns.begin(),towns.end(),[](auto& t){return t.population>1000000;});
    REQUIRE(city!=towns.end());
    const auto& paths=plan.waterfronts();
    bool central=false,outer=false;
    for (unsigned id=0;id<paths.size();++id) {
        const auto* walk=paths.ocean(id);
        if (!walk) continue;
        const auto& mid=walk->ring[walk->ring.size()/2];
        const auto d=glm::distance(mid.at,city->centre);
        if (!walk->boulevard()) {
            if (d<13500.) outer=true;
            continue;
        }
        if (d>650.) continue;
        CHECK(walk->width==7.5);
        CHECK(std::count_if(plan.plots().begin(),plan.plots().end(),[&](const auto& plot){
            return glm::distance(mid.at,plot.centre)<530.;
        })>90);
        const auto& roads=plan.roads().roads;
        const auto street=std::find_if(roads.begin(),roads.end(),[&](auto& r){
            return r.seafront && town::segmentDistance(mid.edge(13.),r.pts.front(),r.pts.back())<.01;
        });
        REQUIRE(street!=roads.end());
        CHECK(plan.roadHasAccess(std::size_t(street-roads.begin())));
        central=true;
    }
    CHECK(central);
    CHECK(outer);
}
