#include "dry_farms.hpp"
#include "gen/cell.hpp"
#include "gen/colliders.hpp"
#include "gen/field_mesh.hpp"
#include "gen/terrain_mesh.hpp"
#include "gen/track_approach.hpp"
#include "road_surface.hpp"
#include "country_bends.hpp"
#include "junction.hpp"
#include "mountain_grade.hpp"
#include "rural_surface.hpp"
#include "shared_plan.hpp"

#include <doctest.h>
#include <algorithm>
#include <cmath>

namespace {
struct Bends {
    double length=0., turning=0., degrees=0., tight=0.;
    std::vector<double> shares, severity;
    int rightAngles=0;

    void survey(const std::vector<glm::dvec2>& p) {
        std::vector<double> arc{0.};
        double theta=0.;
        auto finish=[&] {
            rightAngles+=std::abs(theta)>70. && std::abs(theta)<110.;
            theta=0.;
        };
        for (std::size_t k=1;k<p.size();++k) {
            arc.push_back(arc.back()+glm::distance(p[k],p[k-1]));
            if (k<2) continue;
            const auto a=p[k-1]-p[k-2], b=p[k]-p[k-1];
            const double angle=glm::degrees(std::atan2(a.x*b.y-a.y*b.x,glm::dot(a,b)));
            if (angle*theta<0.) finish();
            theta+=angle;
        }
        finish();
        auto at=[&](double s) {
            const auto hi=std::upper_bound(arc.begin()+1,arc.end()-1,s)-arc.begin();
            return glm::mix(p[hi-1],p[hi],(s-arc[hi-1])/(arc[hi]-arc[hi-1]));
        };
        const int n=int(std::ceil(arc.back()/5.));
        const double ds=arc.back()/n;
        double active=0.,total=0.;
        for (int j=0;j<n;++j) {
            const double s=(j+.5)*ds;
            const auto a=at(s)-at(s-20.),b=at(s+20.)-at(s);
            const double turn=std::atan2(std::abs(a.x*b.y-a.y*b.x),glm::dot(a,b));
            if (turn<std::atan(.03)) continue;
            active+=ds;
            total+=glm::degrees(turn)*ds;
            if (turn>=.125) tight+=ds;
        }
        shares.push_back(100.*active/arc.back());
        severity.push_back(active>0. ? total/active : 0.);
        length+=arc.back();
        turning+=active;
        degrees+=total;
    }
    void report(const char* type) {
        REQUIRE(!shares.empty());
        std::sort(shares.begin(),shares.end());
        std::sort(severity.begin(),severity.end());
        const auto n=shares.size();
        MESSAGE(std::string(type)," ",n," routes ",length/1000.," km, ",100.*turning/length,"% turning (p10/p50/p90 ",
                shares[n/10],"/",shares[n/2],"/",shares[9*n/10],"), ",(turning>0. ? degrees/turning : 0.),
                " deg/20 m in turns (p10/p50/p90 ",severity[n/10],"/",severity[n/2],"/",severity[9*n/10],
                "), ",100.*tight/length,"% tight, ",rightAngles," turns of 70-110 degrees");
    }
};

TEST_CASE("road bend profiles vary both sharpness and time in curves without introducing sudden turns") {
    using namespace town;
    for (const auto& style : {kStreetBends,kCountryBends,kMountainBends,kArterialBends,kMotorwayBends,kMetroBends,kTrunkBends}) {
        constexpr int count=24;
        const double length=count*style.region;
        const auto turns=bends(length,Rng(1234),style);
        REQUIRE(!turns.empty());
        double shortest=1e9,longest=0.,previous=0.;
        double covered[count]{};
        for (const auto& turn:turns) {
            REQUIRE(turn.span>0.);
            CHECK(turn.start>=previous);
            previous=turn.start+turn.span;
            CHECK(previous<=length);
            CHECK(std::abs(turn.at(turn.start))<1e-8);
            CHECK(std::abs(turn.at(previous))<1e-8);
            CHECK(bendOffset(turns,turn.start+turn.span*.5)==doctest::Approx(turn.offset));
            const double radius=turn.span*turn.span/(24.*std::abs(turn.offset));
            shortest=std::min(shortest,radius);
            longest=std::max(longest,radius);
            const int section=int(turn.start/style.region);
            REQUIRE(section<count);
            covered[section]+=turn.span/style.region;
        }
        const auto [low,high]=std::minmax_element(std::begin(covered),std::end(covered));
        CHECK(*low>=style.fraction.x);
        CHECK(*high<=style.fraction.y);
        CHECK(*high-*low>.14);
        CHECK(shortest>=style.minimum-.001);
        CHECK(longest>shortest*1.35);
    }
    CHECK(kMotorwayBends.minimum>=600.);
    CHECK(kMountainBends.minimum<50.);
}

TEST_CASE("generated road bend coverage by road class, including constraints at joins") {
    using namespace town;
    Bends street,collector,arterial,motorway,mountain,intercity;
    for (const auto& road:plan42().roads().roads) {
        if (road.slip || road.pts.size()<3 || glm::distance(road.pts.front(),road.pts.back())<100.) continue;
        if (mountainRoad(road)) { mountain.survey(road.pts); continue; }
        if (road.intercity) { intercity.survey(road.pts); continue; }
        if (road.kind==RoadKind::Street) street.survey(road.pts);
        if (road.kind==RoadKind::Collector) collector.survey(road.pts);
        if (road.kind==RoadKind::Arterial) arterial.survey(road.pts);
        if (road.kind==RoadKind::Highway) motorway.survey(road.pts);
    }
    street.report("Street");
    collector.report("Collector");
    arterial.report("Arterial");
    motorway.report("Regional motorway");
    intercity.report("Intercity");
    mountain.report("Mountain pass");
    CHECK(motorway.tight/motorway.length<.05);
    CHECK(intercity.tight/intercity.length<.05);
    CHECK(collector.turning/collector.length>motorway.turning/motorway.length);
}

TEST_CASE("long farm approaches turn across the fields and avoid steep climbs") {
    const auto& plan=plan42();
    Bends lanes;
    int longLane=0,bent=0,steep=0;
    for (const auto& track:plan.tracks()) {
        const auto a=track.pts.front(),b=track.pts.back();
        if (glm::distance(a,b)<250. || town::dirtTrack(plan,track)) continue;
        ++longLane;
        lanes.survey(track.pts);
        bent+=std::any_of(track.pts.begin(),track.pts.end(),[&](auto p){
            return town::segmentDistance(p,a,b)>5.;
        });
        // Include every lane beside a rail crossing. The last metre off
        // the ballast used to exceed 40% on two otherwise gentle drives.
        if (longLane%10 && std::none_of(track.pts.begin(),track.pts.end(),[&](auto p) {
            return plan.localRail().near(p,25.);
        })) continue;
        double height=plan.island().ground(a);
        for (std::size_t i=1;i<track.pts.size();++i) {
            const auto from=track.pts[i-1],to=track.pts[i];
            const double len=glm::distance(from,to);
            const int n=int(std::ceil(len/10.));
            for (int j=1;j<=n;++j) {
                const auto p=glm::mix(from,to,double(j)/n);
                const double next=plan.island().ground(p);
                if (glm::distance(p,b)>65. && std::abs(next-height)>.156*len/n+.001) {
                    ++steep;
                    MESSAGE("steep ",p.x," ",p.y," grade ",std::abs(next-height)*n/len," from ",glm::distance(p,a),
                            " cut ",plan.island().groundBeforeRoadCuts(p)-next);
                }
                height=next;
            }
        }
    }
    lanes.report("Farm");
    MESSAGE(bent," of ",longLane," long paved farm accesses bend, ",steep," steep samples");
    CHECK(lanes.rightAngles<1.85*longLane);
    CHECK(lanes.rightAngles>.5*longLane);
    CHECK(lanes.turning>.4*lanes.length);
    CHECK(bent>.85*longLane);
    CHECK(steep==0);
    CHECK(town::kTrackHalf>=1.9);
}

TEST_CASE("country road windows preserve routes, spurs and village streets from the wider survey") {
    const auto& plan=plan42();
    const auto& land=plan.island();
    int sampled=0;
    for (double offset:{-215000.,17000.}) {
        const auto centre=land.mainCentre()+land.beachDir()*offset;
        const auto wide=plan.countryRoads(centre-9000.,centre+9000.);
        for (const auto& road:wide.roads) {
            const auto& line=road.road->pts;
            for (const auto point:{line.front(),line[line.size()/2],line.back()}) {
                if (glm::length(point-centre)>8700.) continue;
                const auto lo=point-55.,hi=point+55.;
                const auto nearby=plan.countryRoads(lo,hi);
                std::vector<std::uint64_t> expected,found;
                for (const auto& ref:wide.roads) {
                    const auto& pts=ref.road->pts;
                    for (std::size_t k=1;k<pts.size();++k) {
                        auto a=pts[k-1],b=pts[k];
                        if (!town::cropLine(a,b,lo,hi)) continue;
                        expected.push_back(ref.seedId);
                        break;
                    }
                }
                for (const auto& ref:nearby.roads) found.push_back(ref.seedId);
                CHECK(expected==found);
                ++sampled;
            }
        }
    }
    CHECK(sampled>40);
}

TEST_CASE("rural paving retains winding narrow roads and half of very remote access spurs stay dirt") {
    const auto& plan=plan42();
    const auto& land=plan.island();
    Bends drives;
    int touring=0, windingPairs=0;
    double narrowest=10.,widest=0.;
    int through=0,unpaved=0,narrow=0,winding=0,remote=0,remoteDirt=0,local=0,localDirt=0;
    for (const auto centre:{land.mainCentre()-land.beachDir()*215000.,
                            land.mainCentre()+land.beachDir()*550000.,
                            land.mainCentre()+land.beachDir()*17000.}) {
        const auto roads=plan.countryRoads(centre-14000.,centre+14000.);
        for (const auto& ref:roads.roads) {
            const auto& r=*ref.road;
            if (r.kind!=town::RoadKind::Collector) continue;
            const auto a=r.pts.front(),b=r.pts.back();
            if (r.deadEnd) {
                if (r.width>=5.) continue;
                if (town::remoteAccess(plan,b)) { ++remote; remoteDirt+=r.dirt; }
                else { ++local; localDirt+=r.dirt; }
                CHECK(r.width>3.);
                continue;
            }
            if (!r.dirt && r.width>=5.55 && r.width<=6.65 && glm::distance(a,b)>1100.) {
                ++touring;
                drives.survey(r.pts);
                narrowest=std::min(narrowest,r.width);
                widest=std::max(widest,r.width);
                int signs=0;
                for (std::size_t i=2;i<r.pts.size();++i) {
                    const auto in=glm::normalize(r.pts[i-1]-r.pts[i-2]),out=glm::normalize(r.pts[i]-r.pts[i-1]);
                    const double turn=in.x*out.y-in.y*out.x;
                    if (std::abs(turn)>.035) signs|=turn>0. ? 1 : 2;
                }
                windingPairs+=signs==3;
            }
            ++through;
            unpaved+=r.dirt;
            if (r.dirt || r.width>=6.) continue;
            ++narrow;
            winding+=std::any_of(r.pts.begin(),r.pts.end(),[&](auto p){
                return town::segmentDistance(p,a,b)>15.;
            });
        }
    }
    drives.report("Cross-country");
    MESSAGE(unpaved," dirt of ",through," through roads, ",winding," winding of ",narrow,
            " narrow paved roads, ",remoteDirt," dirt of ",remote," remote spurs, ",localDirt," of ",local," local");
    MESSAGE(windingPairs," of ",touring," cross-country drives link opposite bends, widths ",narrowest," to ",widest);
    const auto n=drives.shares.size();
    CHECK(drives.shares[n*9/10]-drives.shares[n/10]>28.);
    CHECK(drives.severity[n*9/10]-drives.severity[n/10]>2.);
    CHECK(drives.tight/drives.length>.035);
    CHECK(drives.tight/drives.length<.23);
    CHECK(widest-narrowest>.9);
    CHECK(windingPairs>touring*.7);
    CHECK(touring>100);
    CHECK(through>100);
    CHECK(unpaved>5);
    CHECK(unpaved*5<through);
    CHECK(narrow>35);
    CHECK(winding>.7*narrow);
    CHECK(remote>=12);
    CHECK(remoteDirt>=.25*remote);
    CHECK(remoteDirt<=.75*remote);
}

float surface(const std::vector<Vertex>& v,Material material,glm::dvec2 pos) {
    const auto flat=[](glm::vec3 p){return glm::dvec2(p.x,p.z);};
    const auto cross=[](auto a,auto b){return a.x*b.y-a.y*b.x;};
    float top=-1.e6f;
    for (std::size_t k=0;k<v.size();k+=3) {
        if (v[k].material!=std::uint32_t(material)) continue;
        const auto a=v[k].pos,b=v[k+1].pos,c=v[k+2].pos;
        const auto u=flat(b-a),w=flat(c-a),p=pos-flat(a);
        const double area=cross(u,w);
        if (std::abs(area)<1.e-9) continue;
        const double x=cross(p,w)/area,y=cross(u,p)/area;
        if (x>=-.0001 && y>=-.0001 && x+y<=1.0001)
            top=std::max(top,float(a.y+x*(b.y-a.y)+y*(c.y-a.y)));
    }
    return top;
}

TEST_CASE("farm access ramps reach higher carriageways with the same pavement for rendering, grip and contact") {
    const auto& plan=plan42();
    int local=0,remote=0,localDirt=0,remoteDirt=0;
    std::array<bool,2> checked{};
    for (const auto& track:plan.tracks()) {
        const bool dirt=town::dirtTrack(plan,track);
        if (town::remoteAccess(plan,track.pts.front())) {++remote; remoteDirt+=dirt;}
        else {++local; localDirt+=dirt;}
        if (checked[dirt]) continue;
        const auto gate=track.pts.back(), prior=track.pts[track.pts.size()-2];
        if (glm::distance(prior,gate)<45. || plan.metro().tile(town::layoutAt(gate))) continue;
        const auto cell=grid::cellAt(gate.x,gate.y);
        const auto origin=grid::cellOrigin(cell),p=gate-origin;
        if (glm::any(glm::greaterThan(glm::abs(p-128.),glm::dvec2(80.)))) continue;
        const gen::TrackApproach ramp(plan,gate,origin);
        if (!ramp.road || !ramp.road->grade || ramp.road->sidewalk>0.) continue;
        const auto toward=glm::normalize(prior-gate);
        if (std::abs(glm::dot(toward,ramp.axis))>.45) continue;
        const double rise=ramp.road->gradeAt(ramp.arc)-plan.island().ground(gate);
        if (rise<.6 || rise>1.8) continue;
        const auto grip=gate+toward*30.;
        CAPTURE(gate.x); CAPTURE(gate.y); CAPTURE(dirt);
        MESSAGE("gate ",gate.x," ",gate.y," rise ",rise," dirt ",dirt);
        const auto material=dirt ? Material::DirtTrack : Material::Asphalt;
        for (int lod:{0,1,2}) {
            std::vector<Vertex> ground,trackMesh;
            gen::TerrainSurface mesh(ground,gen::terrainQuads(lod),grid::kCellSize);
            gen::addTerrain(ground,plan.island(),cell,lod,nullptr,&mesh);
            gen::addTracks(trackMesh,plan,cell,lod,mesh);
            const auto contact=surface(trackMesh,material,p+toward*.15);
            CHECK(std::abs(contact-ramp.height(gate,0.,lod))<.055);
            if (lod) continue;
            const auto triangles=gen::collisionSurface(plan,cell,gen::planCell(plan,cell));
            REQUIRE(triangles.size()>=ground.size()+trackMesh.size());
            CHECK(std::equal(trackMesh.begin(),trackMesh.end(),triangles.begin()+ground.size(),
                             [](const Vertex& v,glm::vec3 p){return v.pos==p;}));
            bool bare=!dirt;
            CHECK(town::pavedForDriving(plan,{grip.x,plan.island().ground(grip),grip.y},nullptr,&bare)!=dirt);
            CHECK(bare==dirt);
        }
        checked[dirt]=true;
    }
    MESSAGE(localDirt," dirt of ",local," local farm tracks, ",remoteDirt," of ",remote," remote");
    CHECK(checked[0]);
    CHECK(checked[1]);
    CHECK(local>200);
    CHECK(localDirt>local*.09);
    CHECK(localDirt<local*.20);
    CHECK(remote>100);
    CHECK(remoteDirt>remote*.38);
    CHECK(remoteDirt<remote*.62);
}
}

#include "city_grip.hpp"

TEST_CASE("country roads: a third of long runs get three to seven sweeping turns per kilometre") {
    int selected=0,tight=0;
    for (int seed=0;seed<240;++seed) {
        const town::CountryBends road(3000.,Rng(seed),true),ordinary(3000.,Rng(seed),false);
        if (road.offset(100.)==ordinary.offset(100.)) continue;
        ++selected;
        CHECK(road.offset(0.)==0.);
        CHECK(road.offset(3000.)==0.);
        int turns=0;
        for (int x=5;x<3000;x+=5) {
            const auto a=road.offset(x)-road.offset(x-5),b=road.offset(x+5)-road.offset(x);
            turns+=a*b<0.;
            tight+=std::abs(a-b)>25./105.;
            REQUIRE(std::abs(a-b)<25./40.);
        }
        CHECK(turns>=9);
        CHECK(turns<=21);
    }
    CHECK(selected>60);
    CHECK(selected<105);
    CHECK(tight>0);
}

TEST_CASE("country roads: published rural junctions include at most four arms including access and village streets") {
    const auto& plan=plan42();
    const auto& land=plan.island();
    int junctions=0;
    for (double offset:{215000.,-550000.}) {
        const auto centre=land.mainCentre()-land.beachDir()*offset;
        const auto view=plan.countryRoads(centre-14010.,centre+14010.);
        town::JunctionMap<town::JunctionSet> arms;
        for (const auto& ref:view.roads) for (auto p:{ref.road->pts.front(),ref.road->pts.back()})
            if (glm::all(glm::lessThan(glm::abs(p-centre),glm::dvec2(14000.)))) arms.try_emplace(town::JunctionKey(p));
        const auto count=[&](const town::Road& road) {
            const auto& line=road.pts;
            for (std::size_t k=0;k<line.size();++k) {
                auto p=arms.find(town::JunctionKey(line[k]));
                if (p==arms.end()) continue;
                if (k) p->second.emplace(line[k-1]);
                if (k+1<line.size()) p->second.emplace(line[k+1]);
            }
        };
        for (const auto& ref:view.roads) count(*ref.road);
        for (const auto& road:plan.roads().roads) count(road);
        for (const auto& [key,exits]:arms) {
            if (exits.size()<3) continue;
            ++junctions;
            CAPTURE(key.x); CAPTURE(key.z);
            CHECK(exits.size()<=4);
        }
    }
    CHECK(junctions>70);
}
