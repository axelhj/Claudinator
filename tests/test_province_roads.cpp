#include "atlas_roads.hpp"
#include "gen/metro_skyline.hpp"
#include "gen/road_mesh.hpp"
#include "gen/city_ground.hpp"
#include "gen/terrain_mesh.hpp"
#include "gen/upland.hpp"
#include "junction.hpp"
#include "map_passes.hpp"
#include "road_runs.hpp"
#include "traffic/lanes.hpp"
#include "start_region.hpp"
#include "shared_plan.hpp"
#include "urban_flyovers.hpp"

#include <doctest.h>
#include <algorithm>
#include <numbers>

namespace {
using namespace town;
using namespace town::province;

TEST_CASE("regional roads: preserve three alignments in ten, sweeping highways and rare reversals") {
    AlignmentSeries series;
    int hairpins=0,straight=0;
    for (int batch=0;batch<100;++batch) {
        int original=0;
        for (int i=0;i<10;++i) {
            const auto seed=rng::hash(42,batch,i);
            const auto choice=series.next(seed,false);
            CHECK(choice==series.next(seed,false));
            CHECK(series.next(seed,true)!=Alignment::Hairpin);
            series.accept(choice);
            original+=choice==Alignment::Original;
            hairpins+=choice==Alignment::Hairpin;
            straight+=choice==Alignment::Straight;
        }
        CHECK(original==3);
    }
    CHECK(hairpins>5);
    CHECK(hairpins<65);
    CHECK(straight>45);
    constexpr double run=42000.;
    for (const bool fast:{false,true}) {
        const Course level(42,Alignment::Straight,fast,run,1.);
        const Course curves(42,Alignment::Winding,fast,run,1.);
        double peak=0.,turn=0.,last=0.;
        for (double s=0;s<run;s+=50.) {
            CHECK(level.at(s)==0.);
            peak=std::max(peak,std::abs(curves.at(s)));
            const double heading=std::atan((curves.at(s+50.)-curves.at(s))/50.);
            turn+=std::abs(heading-last);
            last=heading;
        }
        CHECK(peak>620.);
        if (fast) CHECK(turn<32.);
        else CHECK(turn>50.);
    }
    std::vector<Point> line{{0.,0.}};
    reversal(line,{2100.,0.},75.*std::numbers::pi/180.);
    double lo=0.,hi=0.;
    for (std::size_t i=1;i<line.size();++i) {
        const auto v=line[i]-line[i-1];
        REQUIRE(v.x>0.);
        const double degrees=std::atan2(v.y,v.x)*180./std::numbers::pi;
        lo=std::min(lo,degrees);
        hi=std::max(hi,degrees);
    }
    CHECK(hi-lo>149.);
    CHECK(hi-lo<=150.);
}

TEST_CASE("regional roads: long and short turns vary along one motorway with continuous headings") {
    const Course path(42,Alignment::Winding,true,90000.,1.);
    const Course chart(42,Alignment::Winding,true,90000.,1.,62.);
    double previous=0.,last=0.,brief=1.e6,longest=0.;
    int reversals=0;
    for (double s=25.;s<90000.;s+=25.) {
        const double left=(path.at(s)-path.at(s-25.))/25.;
        const double right=(path.at(s+25.)-path.at(s))/25.;
        CHECK(std::abs(std::atan(right)-std::atan(left))<.105);
        CHECK(chart.at(s)==path.at(s));
        if ((right-left)*previous<0.) {
            const double arc=s-last;
            brief=std::min(brief,arc);
            longest=std::max(longest,arc);
            ++reversals;
            last=s;
        }
        previous=right-left;
    }
    CHECK(brief<180.);
    CHECK(longest>680.);
    CHECK(reversals>65);
}

TEST_CASE("regional roads: public links reach the far side of a valley without adding five-way junctions") {
    std::vector<Terminal> stops{{{0.,0.}},{{45000.,0.}},{{45000.,45000.}},{{0.,45000.}}};
    std::array<int,4> count{};
    linkRoutes(stops,[&](int a,int b,bool motorway) {
        CHECK_FALSE(motorway);
        ++count[a];
        ++count[b];
        return true;
    });
    for (int arms:count) CHECK(arms==2);
}

TEST_CASE("regional roads: motorway traffic eases into the avenue lane before the link") {
    const std::vector<Road> roads{
        {RoadKind::Arterial,15.,2.5,-1,false,{{-64.,0.},{0.,0.}}},
        {RoadKind::Highway,24.,0.,-1,false,{{0.,0.},{48.,0.},{320.,0.}}},
        {RoadKind::Arterial,15.,0.,-1,false,{{320.,0.},{384.,0.}}}
    };
    RoadView view;
    for (const auto& road:roads) view.roads.push_back({&road,0});
    const auto graph=traffic::buildLanes(plan42(),&view);
    int approaches=0;
    for (const auto& lane:graph.lanes) if (lane.motorway) {
        ++approaches;
        REQUIRE(lane.length()>316.);
        const auto sign=lane.dir(0.).x>0. ? 1. : -1.;
        for (double distance:{0.,55.,116.}) {
            const double expected=distance==0. ? 3.75 : distance==55. ? 5.25 : 6.75;
            for (double s:{distance,lane.length()-distance}) {
                CAPTURE(s);
                CHECK(std::abs(sign*lane.point(s).y-expected)<.04);
            }
        }
        REQUIRE(lane.next.size()==1);
        const auto& link=graph.lanes[lane.next.front()];
        for (const auto& p:link.pts) CHECK(std::abs(sign*p.y-3.75)<.04);
    }
    CHECK(approaches==2);
}

void checkPassMesh(const Plan& plan,const Road& road) {
    const auto& land=plan.island();
    const auto p=*std::max_element(road.pts.begin(),road.pts.end(),[&](auto a,auto b){
        return land.ground(a)<land.ground(b);
    });
    const auto cell=grid::cellAt(p.x,p.y);
    const gen::CityGround city(plan,cell);
    std::vector<Vertex> collision;
    gen::TerrainSurface contacts(collision,32,grid::kCellSize);
    gen::addCellTerrain(collision,plan,cell,0,nullptr,contacts,nullptr);
    for (int lod=0;lod<3;++lod) {
        CAPTURE(lod);
        std::vector<Vertex> mesh;
        gen::TerrainSurface surface(mesh,32,grid::kCellSize);
        gen::addCellTerrain(mesh,plan,cell,lod,&city,surface,nullptr);
        REQUIRE(surface.quadOffsets.size()==std::size_t(surface.n*surface.n+1));
        if (!lod) REQUIRE(mesh.size()==collision.size());
        double area=0.;
        int fine=0,coarse=0;
        bool match=true;
        for (std::size_t k=0;k<surface.quadOffsets.back();k+=3) {
            const auto a=mesh[k].pos,b=mesh[k+1].pos,c=mesh[k+2].pos;
            const auto size=glm::cross(b-a,c-a).y;
            area+=.5*size;
            fine+=size<=(lod<2 ? 1.f : 4.f);
            coarse+=size>4.f;
            match &= size>0.f && mesh[k].normal.y>0.f;
            if (!lod) for (int v=0;v<3;++v) match &= mesh[k+v].pos==collision[k+v].pos;
        }
        CHECK(match);
        CHECK(area==grid::kCellSize*grid::kCellSize);
        CHECK(fine>500);
        if (lod==2) CHECK(coarse>500);
    }
}

// The same mountain-road records drive the atlas markers, the terrain
// shelves and the lane graph. A high dot alone is not a usable pass.
void checkPasses(const Plan& plan) {
    const auto& net=plan.roads();
    const auto& land=plan.island();
    const MapPasses markers(plan);
    JunctionSet publicRoad;
    const RoadRuns runs(net);
    for (std::size_t i=0;i<net.roads.size();++i) {
        const auto& road=net.roads[i];
        if (road.kind!=RoadKind::Arterial || !plan.roadHasAccess(i)) continue;
        for (std::size_t k=1;k+1<road.pts.size();++k) publicRoad.emplace(road.pts[k]);
    }
    const auto peak=std::max_element(markers.all.begin(),markers.all.end(),[](auto& a,auto& b){return a.high<b.high;});
    REQUIRE(peak!=markers.all.end());
    checkPassMesh(plan,net.roads.at(peak->road));
    int alpine=0,forest=0;
    for (const auto& marker:markers.all) {
        const auto& road=net.roads.at(marker.road);
        CAPTURE(marker.road);
        CHECK(plan.roadHasAccess(marker.road));
        CHECK(publicRoad.contains(JunctionKey(road.pts.front())));
        CHECK(publicRoad.contains(JunctionKey(road.pts.back())));
        double trees=0.,length=0.,slope=0.;
        for (std::size_t k=1;k<road.pts.size();++k) {
            const auto p=road.pts[k];
            const auto before=road.pts[k-1];
            const auto ds=glm::distance(p,before);
            runs.visit(glm::min(p,before),glm::max(p,before),[&](RoadRuns::Run run) {
                const auto& line=net.roads[run.road].pts;
                for (auto j=run.first;j<run.end;++j) {
                    if (run.road==marker.road && k+1>=j && j+1>=k) continue;
                    const auto hit=segmentCross(before,p,line[j-1],line[j]);
                    if (!hit) continue;
                    CAPTURE(run.road); CAPTURE(j); CAPTURE(k);
                    const bool atStart=k==1 && hit->x<1.e-6;
                    const bool atEnd=k+1==road.pts.size() && hit->x>1.-1.e-6;
                    CHECK((atStart || atEnd));
                }
            });
            slope=std::max(slope,std::abs(road.gradeAt(length+ds)-road.gradeAt(length))/ds);
            length+=ds;
            const auto h=land.groundBeforeRoadCuts(p);
            if (h>430. && h<970.) {
                const auto habitat=gen::upland::habitat(land,p,h);
                if (habitat.tundra<.2 && (habitat.pine>.28 || habitat.woods>.82)) trees+=ds;
            }
        }
        CHECK(std::abs(length-marker.metres)<.01);
        CHECK(slope<.2022);
        const double gain=marker.high-std::max(road.gradeAt(0.),road.gradeAt(length));
        alpine+=marker.high>2200. && gain>1000. && length>30000.;
        forest+=marker.high<1100. && trees>7500. && trees>length*.7;
    }
    MESSAGE(alpine," high alpine passes and ",forest," forest passes on ",markers.all.size()," scenic routes");
    CHECK(markers.all.size()>=32);
    CHECK(alpine>=2);
    CHECK(forest>=2);
}

void checkSidewalks(const Plan& plan) {
    for (const auto& road:plan.metro().roads()) {
        if (road.kind!=MetroRoadKind::Arterial || glm::distance(road.a,road.b)<440.) continue;
        const auto mid=(road.a+road.b)*.5;
        const auto cell=grid::cellAt(mid.x,mid.y);
        const auto origin=grid::cellOrigin(cell);
        const auto gap=glm::abs(mid-origin-grid::kCellSize*.5);
        if (std::max(gap.x,gap.y)>grid::kCellSize*.5-55.) continue;
        const auto side=[&](const std::vector<Vertex>& mesh) {
            const auto d=glm::normalize(road.b-road.a);
            int sides=0;
            for (const auto& v:mesh) if (v.material==std::uint32_t(Material::Paving)) {
                const auto p=origin+Point(v.pos.x,v.pos.z)-mid;
                if (std::abs(glm::dot(p,d))>52.) continue;
                const double x=glm::dot(p,Point(-d.y,d.x));
                if (std::abs(std::abs(x)-10.)<.08) sides|=x<0 ? 1 : 2;
            }
            return sides;
        };
        std::vector<Vertex> ground,near,far;
        gen::addRoads(near,plan,cell,2);
        gen::TerrainSurface surface(ground,32,grid::kCellSize);
        gen::addTerrainPatch(ground,plan.island(),origin,grid::kCellSize,32,0.f,0.,nullptr,false,&surface);
        gen::addFarRoads(far,plan,origin,grid::kCellSize,surface,false);
        CHECK(side(near)==3);
        CHECK(side(far)==3);
        return;
    }
    FAIL("no interior section of an urban arterial was sampled");
}

TEST_CASE("regional roads: grade separation, loaded atlas geometry and distant sidewalk bands" *
          doctest::test_suite("full")) {
    using atlas::Network;
    const auto frame=startingWindow(planet(42)[0]);
    const Plan plan(frame);
    const auto& net=plan.roads();
    int ramps=0,express=0,city=0;
    JunctionSet through;
    for (const auto& r:net.roads) {
        if (r.slip) ++ramps;
        if (r.kind!=RoadKind::Highway) continue;
        express+=r.crosstown;
        if (r.crosstown && r.pts.front()!=r.pts.back())
            for (auto p:{r.pts.front(),r.pts.back()}) {
                const auto& metro=plan.metro();
                const auto& ids=metro.roadsIn(layoutAt(p));
                const auto tied=std::any_of(ids.begin(),ids.end(),[&](auto id) {
                    const auto& street=metro.roads()[id];
                    return segmentDistance(p,street.a,street.b)<.01;
                });
                const auto transition=std::any_of(net.roads.begin(),net.roads.end(),[&](auto& other) {
                    if (&other==&r || (other.pts.front()!=p && other.pts.back()!=p)) return false;
                    if (other.kind==RoadKind::Arterial) return true;
                    // A crossing can split a continuous beltway into
                    // two motorway records. Require a real continuation.
                    if (other.kind!=RoadKind::Highway || other.slip) return false;
                    const auto arm=[&](const Road& road) {
                        const auto& line=road.pts;
                        return glm::normalize((line.front()==p ? line[1] : line[line.size()-2])-p);
                    };
                    return glm::dot(arm(r),arm(other))<-.98;
                });
                CHECK((tied || transition));
            }
        for (std::size_t k=1;k+1<r.pts.size();++k) through.emplace(r.pts[k]);
    }
    for (const auto& r:net.roads) if (!r.slip && r.kind!=RoadKind::Highway)
        for (auto p:r.pts) if (through.contains(JunctionKey(p)) && plan.metro().tile(layoutAt(p))) ++city;
    const auto graph=traffic::buildLanes(plan);
    std::vector<int> in(net.roads.size()),out(net.roads.size());
    for (const auto& a:graph.lanes) if (!a.link)
        for (auto k:a.next) {
            const auto& b=graph.lanes[graph.lanes[k].next.front()];
            if (!net.roads[a.road].slip) ++in[b.road];
            if (!net.roads[b.road].slip) ++out[a.road];
        }
    for (std::size_t i=0;i<net.roads.size();++i) if (net.roads[i].slip) {
        CAPTURE(i);
        CHECK(in[i]>0);
        CHECK(out[i]>0);
    }
    CHECK(city==0);
    CHECK(ramps>40);
    CHECK(express>=2);
    int spans=0;
    for (const auto& v:net.viaducts) if (v.crossing) {
        const interchange::Path line(net.roads.at(v.road));
        CHECK(v.s0>=-.01);
        CHECK(v.s1<=line.arc.back()+.01);
        for (double at:v.under) CHECK(v.clearUnder(at));
        ++spans;
    }
    CHECK(spans>10);
    Network::Loaded loaded;
    atlas::includeRoads(loaded,plan);
    const auto k=frame.province;
    const auto tile=loaded.find({frame.id,k.x,k.y});
    REQUIRE(tile!=loaded.end());
    const atlas::Camera view{centre(k),410.};
    const auto chart=Network::make(frame,view,{1280,920},std::make_shared<Network::Cache>(),{},{},loaded);
    std::size_t exact=0;
    for (const auto& line:chart.lines) {
        if (line.kind==Network::Rail || cell((line.a+line.b)*.5)!=k) continue;
        REQUIRE(exact<tile->second->size());
        const auto& expected=(*tile->second)[exact++];
        REQUIRE(expected.a==line.a);
        REQUIRE(expected.b==line.b);
    }
    CHECK(exact==tile->second->size());
    CHECK(exact>300);
    checkPasses(plan);
    checkSidewalks(plan);
}
}
