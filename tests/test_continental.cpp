#include "gen/cell.hpp"
#include "gen/city_ground.hpp"
#include "gen/colliders.hpp"
#include "gen/road_mesh.hpp"
#include "gen/terrain_mesh.hpp"
#include "map_image.hpp"
#include "mountain_grade.hpp"
#include "mountain_routes.hpp"
#include "shared_plan.hpp"
#include "terrain_outer.hpp"
#include "weapons.hpp"
#include "missions/generate.hpp"
#include "road_seams.hpp"
#include "road_runs.hpp"
#include "site_clearance.hpp"

#include <doctest.h>
#include <algorithm>
#include <cmath>

namespace {

TEST_CASE("rural road survey clears crossing strips and quays across bin boundaries") {
    const std::vector<town::Airfield> strips{{{-8191.,8190.},{.6,.8},{.8,-.6},4400.,60.}};
    const std::vector<town::Harbour> ports{{town::HarbourKind::Cargo,{8194.,-8193.},{.8,.6},650.,560.,1.}};
    const town::SiteClearance mask(strips,ports,50.);
    const auto& a=strips.front();
    const auto& h=ports.front();
    for (double margin:{0.,50.,120.}) for (int i=-27;i<=27;++i)
        for (int j=-25;j<=25;++j) {
            for (const auto p:{a.at(i*95.,j*90.),h.at(i*33.,j*30.)}) {
                const bool expected=a.covers(p,margin) || h.covers(p,margin);
                CHECK(mask.blocked(p,margin,margin)==expected);
            }
        }
}

TEST_CASE("rural road survey finds the same nearby and crossing segments as a full scan") {
    town::RoadNet net;
    for (int id=0;id<14;++id) {
        auto& road=net.roads.emplace_back();
        road.hood=id%3 ? -1 : id;
        const double x=id%2 ? -2461536. : 2217734.;
        for (int k=0;k<93;++k)
            road.pts.emplace_back(x+k*290.,id*757.+2002.*std::sin(k*.32+id));
    }
    const town::RoadRuns runs(net);
    using Hit=std::pair<std::size_t,std::size_t>;
    std::size_t hits=0,visited=0;
    for (const auto& road:net.roads) {
        for (std::size_t key=0;key<road.pts.size();key+=4) {
            // Include negative coordinates, end points, and boundaries
            // between consecutive runs as well as a wider search.
            const auto p=road.pts[key],q=p+glm::dvec2(273.,-367.);
            for (double r:{0.,town::kFarmReach}) {
                const auto lo=glm::min(p,q)-r,hi=glm::max(p,q)+r;
                const auto match=[&](town::RoadRuns::Run run,std::vector<Hit>& found) {
                    const auto& pts=net.roads[run.road].pts;
                    for (auto k=run.first;k<run.end;++k)
                        if (town::segmentDistance(p,pts[k-1],pts[k])<=r ||
                            town::segmentCross(p,q,pts[k-1],pts[k])) found.emplace_back(run.road,k);
                };
                std::vector<Hit> expected,actual;
                for (std::size_t i=0;i<net.roads.size();++i)
                    match({i,1,net.roads[i].pts.size()},expected);
                runs.visit(lo,hi,[&](auto run) {
                    visited+=run.end-run.first;
                    match(run,actual);
                });
                std::sort(actual.begin(),actual.end());
                CHECK(actual==expected);
                hits+=actual.size();
            }
        }
    }
    CHECK(hits>1000);
    CHECK(visited<300000);
}

TEST_CASE("planetary shared road endpoints agree from either district and at four-way corners") {
    using namespace town::seams;
    for (Point end:{Point(90880.,12500.),Point(-74550.,94550.),Point(span*2.,span*2.)}) {
        const Point start(-span*1.5,-span*1.5);
        std::vector<Point> a{start,end},reverse{end,start};
        connect(a); connect(reverse);
        std::reverse(reverse.begin(),reverse.end());
        CHECK(a==reverse);
        REQUIRE(a.size()>3);
        for (std::size_t i=1;i+1<a.size();++i) {
            CHECK((std::fmod(a[i].x,span)==0. || std::fmod(a[i].y,span)==0.));
            CHECK(glm::length(a[i]-a[i-1])>1.);
        }
        auto again=a;
        connect(again); CHECK(a==again);
    }
}

TEST_CASE("planetary charts wrap without clipping a coastline or losing distance at a seam") {
    for (unsigned seed:{42u,50u,139u}) for (const auto& frame:town::planet(seed)) {
        terrain::Island land(frame.terrainSeed,frame.coreBounds());
        land.setPlanet(); land.extendMainland();
        const double half=frame.bounds.mapHalf();
        for (double s:{-1.,1.}) for (int k=-64;k<=64;++k) {
            const glm::dvec2 p(half*s,half*k/64.);
            REQUIRE(land.shore(p)<-50000.);
            REQUIRE(land.shore({p.y,p.x})<-50000.);
        }
        for (auto v:{glm::dvec2(1.,0.),{-1.,0.},{0.,-1.},{0.,1.},{1.,-1.}}) {
            const auto q=town::locate(frame,v*(half+123.625));
            CHECK(q.region!=frame.id);
            CHECK(glm::distance(q.local,-v*(half-123.625))<1.e-6);
            const auto back=town::locate(town::planet(seed)[q.region],q.local-v*124.);
            CHECK(back.region==frame.id);
            CHECK(glm::distance(back.local,v*(half-.375))<1.e-6);
        }
    }
}


TEST_CASE("planetary desert highway banks use the same sand and moisture as the terrain" * doctest::test_suite("full")) {
    const auto& plan=planOf(town::planet(42)[town::kDesertRegion]);
    unsigned cells=0,ground=0;
    for (const auto& r:plan.roads().roads) {
        if (!r.highwayRoute() || r.pts.size()<5) continue;
        const auto p=r.pts[r.pts.size()/2];
        const auto cell=grid::cellAt(p.x,p.y);
        const auto origin=grid::cellOrigin(cell);
        for (int lod:{0,1,2}) {
            std::vector<Vertex> mesh;
            gen::addRoads(mesh,plan,cell,lod);
            for (const auto& v:mesh) if (v.material==std::uint32_t(Material::Ground)) {
                const auto q=origin+glm::dvec2(v.pos.x,v.pos.z);
                REQUIRE(v.color==plan.island().desertTint(q));
                ++ground;
            }
        }
        if (++cells==6) break;
    }
    MESSAGE("desert road cells ",cells," bank vertices ",ground);
    CHECK(ground>120);
}

TEST_CASE("planetary starter uses an ordinary mainland city with a dry plaza, missions and streets" * doctest::test_suite("full")) {
    const auto& plan=planOf(town::planet(42).front());
    const auto& land=plan.island();
    const auto centre=plan.startCentre();
    const auto& city=plan.towns()[plan.starterTown()];
    CHECK(city.city);
    CHECK_FALSE(city.far);
    CHECK(city.population>=50000);
    REQUIRE(land.planetary());
    REQUIRE(glm::length(centre)>3000.);
    CHECK(land.mainShore(centre)>500.);
    CHECK(land.homeShore({0.,0.})<0.);
    const auto site=weapons::starter(plan);
    REQUIRE(site);
    CHECK(land.ground(site->spawn)>0.);
    CHECK(glm::distance(centre,site->spawn)<650.);
    int squares=0,streets=0;
    for (const auto& plot:plan.plots()) if (plot.square && glm::distance(centre,plot.centre)<650.) ++squares;
    for (const auto& road:plan.roads().roads) if (road.town==plan.starterTown() && road.pts.size()>1) ++streets;
    const auto lakes=land.ponds().all().size();
    int walks=0;
    for (unsigned id=0;id<plan.waterfronts().size();++id)
        walks+=plan.waterfronts().find(plan,id)!=nullptr;
    MESSAGE("starter city ",plan.starterTown()," at ",centre.x,", ",centre.y," squares ",squares," streets ",streets,
            " lakes ",lakes," boardwalks ",walks," airports ",plan.airfields().size());
    CHECK(squares>0);
    CHECK(streets>5);
    const auto tasks=missions::generateMissions(plan);
    CHECK(tasks.size()==missions::kMissions);
    for (auto& m:tasks) {
        CHECK(land.ground(m.start)>0.);
        CHECK(glm::distance(centre,m.start)<3000.);
    }
    for (int h:missions::seriesHomes(plan)) CHECK(plan.hoods()[h].town==plan.starterTown());
    CHECK(plan.station().has_value());
    CHECK(walks*10<int(lakes));
    CHECK(plan.airfields().size()>5);
}


TEST_CASE("continental straits split each outer island in two in the home and desert regions") {
    for (auto seed:{42u,50u,139u}) for (auto id:{0u,town::kDesertRegion}) {
        const auto frame=town::catalogue(seed)[id];
        terrain::Island land(frame.terrainSeed,frame.coreBounds());
        land.extendMainland();
        const auto axis=-land.beachDir();
        const glm::dvec2 side(-axis.y,axis.x);
        int counts[6]{};
        const auto limit=frame.bounds.half()-1.;
        for (int i=-128;i<=128;++i) {
            for (double sideSign:{-1.,1.}) {
                CHECK(land.shore(limit*glm::dvec2(sideSign,i/128.))<0.);
                CHECK(land.shore(limit*glm::dvec2(i/128.,sideSign))<0.);
            }
        }
        for (int j=-94;j<=94;++j) for (int i=-164;i<=164;++i) {
            const glm::dvec2 q(i*24000.,j*24000.);
            const auto p=land.mainCentre()+axis*q.x+side*q.y;
            if (std::abs(q.x)<840000. || !frame.bounds.contains(grid::cellAt(p.x,p.y))) continue;
            const auto shore=land.shore(p);
            const auto d=terrain::outer::divides(land.seed(),q);
            if (std::abs(d.x)<20000. || (d.x>0. && std::abs(d.y)<8500.)) {
                REQUIRE(shore<0.);
                REQUIRE(land.ground(p)<0.);
            }
            if (shore>40000.) ++counts[terrain::outer::landmass(land.seed(),q)];
        }
        CAPTURE(seed); CAPTURE(id);
        for (int samples:counts) CHECK(samples>140);
    }
}

TEST_CASE("continental relief: broad high plains, low basins and remote alpine chains") {
    const auto& land = plan42().island();
    const auto level = [&](glm::dvec2 p) {
        return terrain::outer::plateLevel(land.seed(),p,land.shore(p),terrain::outer::province(land.seed(),p));
    };
    CHECK(level({0.,0.}) == 0.);
    CHECK(terrain::outer::plateLevel(42,{-1350000.,152000.},0.,1.) == 0.);
    int low = 0, high = 0, peaks = 0, dry = 0;
    double summit = 0., largestStep = 0.;
    for (int j=-42; j<=42; ++j) for (int i=-72; i<=72; ++i) {
        const glm::dvec2 p(i*50000.,j*50000.);
        if (glm::length(p)<650000. || land.shore(p)<40000.) continue;
        ++dry;
        const double centre = level(p), adjacent = level(p+glm::dvec2(27000.,0.));
        low += centre<40. && adjacent<65.;
        high += centre>295. && adjacent>265.;
        largestStep = std::max(largestStep,std::abs(level(p+glm::dvec2(100.,0.))-centre));
        const double height = land.ground(p);
        if (height>1750.) ++peaks;
        summit = std::max(summit,height);
    }
    MESSAGE(dry," inland samples, ",high," high plains, ",low," lowland, ",peaks," alpine, summit ",summit);
    CHECK(dry > 2000);
    CHECK(low > dry/5);
    CHECK(high > dry/35);
    CHECK(largestStep < 5.);
    CHECK(peaks > dry/140);
    CHECK(summit > 2450.);
}

TEST_CASE("coastal mountains reach the surf with gentle shoulders between flatter bays") {
    const auto& land=plan42().island();
    int high=0,flat=0;
    // Locate the shore instead of hoping a sparse world grid happens
    // to hit its first few hundred metres. Sample a consistent setback.
    for (int j=-110;j<=110;++j) for (int i=-145;i<=145;++i) {
        glm::dvec2 p(13500.*i,13500.*j),q=p+glm::dvec2(13500.,0.);
        if (glm::length(p)<315000. || (land.shore(p)>360.)==(land.shore(q)>360.)) continue;
        if (land.shore(p)>360.) std::swap(p,q);
        for (int k=0;k<15;++k) {
            const auto mid=(p+q)*.5;
            if (land.shore(mid)>360.) q=mid;
            else p=mid;
        }
        const double shore=land.shore(p);
        if (shore<340.) continue;
        const double cape=terrain::outer::headland(land.seed(),p,shore);
        high+=cape>37. && land.ground(p)>37.;
        flat+=cape<1.;
        CHECK(terrain::outer::headland(land.seed(),p,0.)==0.);
        CHECK(terrain::outer::headland(land.seed(),p,4600.)==0.);
        CHECK(cape<230.);
    }
    MESSAGE(high," coastal slopes and ",flat," unaffected sections");
    CHECK(high>=4);
    CHECK(flat>high);
}

TEST_CASE("mountain roads: both ends meet the network and grades follow the contour") {
    const auto& plan = plan42();
    const auto& net = plan.roads();
    const auto& land = plan.island();
    int nearby = 0, far = 0;
    double greatestRelief=0.,highest=0.;
    double distance=0.,worstGrade=0.,ridgeGrade=0.,steepest=0.,largestCut=0.;
    for (std::size_t id=0; id<net.roads.size(); ++id) {
        const auto& r = net.roads[id];
        if (!town::mountainRoad(r)) continue;
        CAPTURE(id);
        REQUIRE(plan.roadHasAccess(id));
        CHECK_FALSE(r.deadEnd);
        CHECK_FALSE(r.dirt);
        REQUIRE(r.pts.size()>10);
        nearby += glm::length(r.pts.front()) < 75000.;
        far += glm::length(r.pts.front()) > 650000.;
        double arc = 0.;
        for (std::size_t k=1; k<r.pts.size(); ++k) {
            const auto a=r.pts[k-1], b=r.pts[k];
            const double length=glm::distance(a,b);
            const glm::dvec2 side((a.y-b.y)/length,(b.x-a.x)/length);
            const auto p=(a+b)*.5;
            CHECK_FALSE(plan.waterReserved(p,30.));
            CHECK_FALSE(plan.onAirfield(p,50.));
            const double across = std::abs(land.groundBeforeRoadCuts(p+side*9.)-land.groundBeforeRoadCuts(p-side*9.))/18.;
            if (!town::engineeredPass(r)) steepest = std::max(steepest,across);
            greatestRelief=std::max(greatestRelief,std::abs(land.ground(p+side*410.)-land.ground(p-side*410.)));
            highest=std::max(highest,land.ground(p));
            for (double offset : {-2.8,2.8}) {
                const auto edge=p+side*offset;
                const double grade=r.gradeAt(arc+length*.5);
                const double ground=land.ground(edge);
                CHECK(ground < grade+.03);
                largestCut=std::max(largestCut,land.groundBeforeRoadCuts(edge)-ground);
            }
            arc+=length;
        }
        auto& worst=town::engineeredPass(r) ? ridgeGrade : worstGrade;
        for (double s=1.; s<arc; s+=1.)
            worst=std::max(worst,std::abs(r.gradeAt(s)-r.gradeAt(s-1.)));
        for (const auto p : {r.pts.front(),r.pts.back()}) {
            bool connected = false;
            for (std::size_t i=0; i<id; ++i) {
                if (!net.near(i,p,.1) || !plan.roadHasAccess(i)) continue;
                const auto& pts=net.roads[i].pts;
                if (std::find(pts.begin(),pts.end(),p)==pts.end()) continue;
                const double h=town::surfaceHeight(land,net,int(i),p);
                if (std::abs(h-r.gradeAt(p==r.pts.front()?0.:arc))<.01) connected=true;
            }
            CHECK(connected);
        }
        distance+=arc;
    }
    MESSAGE((distance/1000.)," km, max grade ",worstGrade,", ridge grade ",ridgeGrade,", hillside ",steepest,", cut ",largestCut);
    MESSAGE("Highest pass ",highest," m, greatest cross-valley rise ",greatestRelief," m");
    CHECK(greatestRelief>110.);
    CHECK(highest>330.);
    CHECK(nearby >= 2);
    CHECK(far >= 1);
    CHECK(distance > 10000.);
    CHECK(steepest > .2);
    CHECK(steepest < .57);
    CHECK(worstGrade <= .111);
    CHECK(ridgeGrade <= .203);
    CHECK(largestCut > 1.);
}

double surface(const std::vector<glm::vec3>& triangles, glm::dvec2 p) {
    double y = -1.e6;
    const auto flat=[](auto v){return glm::dvec2(v.x,v.z);};
    const auto cross=[](auto u,auto v){return u.x*v.y-u.y*v.x;};
    for (std::size_t i=0; i<triangles.size(); i+=3) {
        const auto a=triangles[i], b=triangles[i+1], c=triangles[i+2];
        const auto u=flat(b)-flat(a), v=flat(c)-flat(a), q=p-flat(a);
        const double area=cross(u,v);
        if (std::abs(area)<1.e-8) continue;
        const double t=cross(q,v)/area, s=cross(u,q)/area;
        if (t>=-1.e-6 && s>=-1.e-6 && t+s<1.+1.e-6)
            y=std::max(y,a.y+t*(b.y-a.y)+s*(c.y-a.y));
    }
    return y;
}

TEST_CASE("mountain roads: uphill wheel track clears terrain at every LOD and matches collision and map") {
    const auto& plan = plan42();
    const auto& land = plan.island();
    double depth = 0.;
    glm::dvec2 at{};
    for (const auto& road : plan.roads().roads) {
        if (!town::mountainRoad(road)) continue;
        for (std::size_t i=5; i+5<road.pts.size(); ++i) {
            const auto a=road.pts[i-1], b=road.pts[i];
            const auto dir=glm::normalize(b-a);
            for (const double sign : {-1.,1.}) {
                const auto p=(a+b)*.5+glm::dvec2(-dir.y,dir.x)*(2.6*sign);
                const auto local=p-grid::cellOrigin(grid::cellAt(p.x,p.y));
                if (glm::any(glm::greaterThan(glm::abs(local-grid::kCellSize*.5),glm::dvec2(110.)))) continue;
                const double cut=land.groundBeforeRoadCuts(p)-land.ground(p);
                if (cut>depth) depth=cut,at=p;
            }
        }
    }
    REQUIRE(depth>.65);
    const auto cell=grid::cellAt(at.x,at.y);
    const auto local=at-grid::cellOrigin(cell);
    const auto physical=surface(gen::collisionSurface(plan,cell,{}),local);
    const gen::CityGround city(plan,cell);
    for (int lod : {0,1,2}) {
        std::vector<Vertex> ground, road;
        gen::addTerrain(ground,land,cell,lod,&city);
        gen::addRoads(road,plan,cell,lod,false);
        std::vector<glm::vec3> asphalt, hillside;
        for (const auto& v : road) if (v.material==std::uint32_t(Material::Asphalt)) asphalt.push_back(v.pos);
        for (const auto& v : ground) hillside.push_back(v.pos);
        const double top=surface(asphalt,local);
        REQUIRE(top>0.);
        CHECK(top>surface(hillside,local));
        CHECK(std::abs(top-physical)<.01);
    }
    const auto map=town::mapImage(plan,128,160.,at);
    CHECK(map[4*(64*128+64)] > 185);
}

}
