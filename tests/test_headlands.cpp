#include "continental_headlands.hpp"
#include "province_survey.hpp"
#include "province_atlas.hpp"
#include "plan.hpp"
#include "terrain_outer.hpp"
#include "world_atlas.hpp"
#include "map_survey.hpp"
#include "map_archipelagos.hpp"

#include <doctest.h>
#include <array>
#include <bitset>
#include <algorithm>
#include <cmath>
#include <optional>

namespace {

using Point=glm::dvec2;
using Key=town::province::Key;
constexpr double edge=town::kChartSpan*.5;

TEST_CASE("map archipelagos: group local islands by chain before jumping to the ocean") {
    auto frame=town::planet(42)[0];
    frame.streaming=true;
    auto land=town::province::terrainBase(frame);
    terrain::IsletGroup local;
    for (double x:{-800.,800.}) for (int id:{2,7})
        local.add({{x,1000.*id},{1,0},{80,50},6.,0.,id});
    local.add({{0.,0.},{1,0},{80,50},6.,0.,9});
    land.setIslets(std::move(local));
    town::MapArchipelagos groups(land,frame);
    for (int id:{2,7}) {
        const auto* group=groups.cycle();
        REQUIRE(group);
        CHECK(group->islands==2);
        CHECK(group->centre()==Point(0.,1000.*id));
        for (Point screen:{Point(1280,720),Point(720,1280)}) {
            const auto view=screen*(.5*group->scale(screen));
            for (const auto& islet:land.islets().all()) if (islet.chain==id)
                CHECK(glm::all(glm::lessThan(glm::abs(islet.centre-group->centre())+islet.radius(),view)));
        }
    }
    const auto* ocean=groups.cycle();
    REQUIRE(ocean);
    CHECK(ocean->scale({1280,720})>100.);
}

TEST_CASE("map archipelagos: an inland start cycles through actual islands on the atlas") {
    for (unsigned id:{0u,3u}) {
        auto frame=town::planet(42)[id];
        frame.streaming=true;
        const auto land=town::province::terrainBase(frame);
        REQUIRE(land.islets().all().empty());
        town::MapArchipelagos groups(land,frame);
        const auto* first=groups.cycle();
        REQUIRE(first);
        CHECK(town::locate(frame,first->centre()).region==id);
        const auto* group=first;
        std::bitset<town::kRegionCount> seen;
        unsigned visits=0;
        do {
            REQUIRE(++visits<=2*town::kRegionCount);
            const auto at=town::locate(frame,group->centre());
            const auto region=town::planet(42)[at.region];
            const auto sheet=town::province::terrainBase(region);
            const auto offset=region.origin-frame.origin;
            bool separate=false;
            for (int chain:{0,1}) {
                std::optional<Point> prior;
                for (int k=0;k<=10;++k) {
                    const auto p=terrain::outer::RegionalPlate::chart(sheet.seed(),
                        terrain::outer::chainCentre(sheet.seed(),chain,k),-sheet.beachDir());
                    if (glm::any(glm::lessThan(p+offset,group->lo)) ||
                        glm::any(glm::greaterThan(p+offset,group->hi)) || sheet.shore(p)<=0.) continue;
                    if (prior && sheet.shore(.5*(p+*prior))<0.) separate=true;
                    prior=p;
                }
            }
            CHECK(separate);
            seen.set(region.id);
            group=groups.cycle();
        } while (group!=first);
        CHECK(seen.count()>1);
    }
}

// Shores used by existing campaigns, before the outer sea was infilled.
double established(const terrain::Island& land,Point p) {
    const auto original=terrain::outer::regionalShore(land.seed(),p,-land.beachDir());
    return terrain::outer::shelfIslands(land.seed(),p,original);
}

TEST_CASE("headlands: settled shores and atlas heights agree on every chart") {
    using namespace town;
    for (auto seed:{42,50,197}) for (auto frame:planet(seed)) {
        CAPTURE(seed);
        CAPTURE(frame.id);
        frame.streaming=true;
        const auto sim=province::terrainBase(frame);
        const auto sheet=atlas::surveyLand(frame);
        int establishedLand=0,moved=0,disagree=0,blocked=0;
        for (int j=-36;j<=36;++j) for (int i=-36;i<=36;++i) {
            const Point p=Point(i+.37,j-.21)*(edge/37.);
            const double coast=sim.shore(p);
            const double old=established(sim,p);
            if (old>0.) {
                ++establishedLand;
                moved+=old!=coast;
            }
            if (coast>0. && old<=0.) blocked+=old> -24000.;
            disagree+=coast!=sheet.shore(p) || sim.height(p)!=sheet.height(p);
        }
        CHECK(establishedLand>400);
        CHECK(moved==0);
        CHECK(blocked==0);
        CHECK(disagree==0);
    }
}

TEST_CASE("headlands: offshore islands keep open water on the chart edges and leave mainland heads intact") {
    using namespace terrain::outer::headlands;
    int islands=0,capes=0;
    for (auto seed:{42,50,197}) for (const auto& frame:town::planet(seed)) {
        const auto sim=town::province::terrainBase(frame);
        const Outline outline(sim.seed());
        for (double side:{-1.,1.}) for (int i=-128;i<=128;++i) {
            for (const auto q:{Point(side,i/128.),Point(i/128.,side)}) {
                CHECK(sim.shore(q*town::kChartSpan*.5)<0.);
                const auto at=q*(.94*town::kChartSpan*.5);
                const auto p=at/(town::kChartSpan*.5);
                const double first=settled(sim.seed(),at,-sim.beachDir(),120000.);
                if (first>=-12000.) continue;
                const double mainland=extend(outline,at,p,std::max(std::abs(p.x),std::abs(p.y)),first);
                const double now=sim.shore(at);
                if (mainland>0.) {
                    CHECK(now==mainland);
                    ++capes;
                } else if (now>0.) {
                    CHECK(mainland< -31000.);
                    ++islands;
                }
            }
        }
    }
    CAPTURE(islands);
    CAPTURE(capes);
    CHECK(islands>100);
    CHECK(capes>100);
}

TEST_CASE("headlands: successive map surveys agree on both sides of each chart seam") {
    using Cell=town::atlas::SurveyCell;
    constexpr int n=Cell::width;
    for (unsigned id:{2u,7u,8u}) {
        auto frame=town::planet(42)[id];
        frame.streaming=true;
        for (int axis:{0,1}) for (double offset:{-.5,.5}) {
            Point at=Point(offset)*edge;
            at[axis]=.5*edge;
            const auto first=Cell::at(at,Cell::last).sample(frame);
            at[axis]+=edge;
            const auto next=Cell::at(at,Cell::last).sample(frame);
            int changed=0;
            for (int i=1;i<n-1;++i) for (int j=1;j<=2;++j) {
                const int a=axis ? (j+Cell::side)*n+i : i*n+j+Cell::side;
                const int b=axis ? j*n+i : i*n+j;
                for (int k=0;k<4;++k) changed+=first[4*a+k]!=next[4*b+k];
            }
            CAPTURE(id);
            CAPTURE(axis);
            CAPTURE(offset);
            CHECK(changed==0);
        }
    }
}

// Compare facing coastlines along the same latitude and longitude.
// Use the plate axes to compare outlines, avoiding differences from
// simply turning the same silhouette on the world sheet.
constexpr int n=96;
struct Profile {
    using Edge=std::array<int,n>;
    std::array<Edge,4> sides{};
    std::bitset<n*n> outline;
    int land=0;

    Profile() { for (auto& side:sides) side.fill(n); }
    void include(int x,int y) {
        sides[0][y]=std::min(sides[0][y],x);
        sides[1][y]=std::min(sides[1][y],n-x-1);
        sides[2][x]=std::min(sides[2][x],y);
        sides[3][x]=std::min(sides[3][x],n-y-1);
        ++land;
    }
    double difference(const Profile& b) const {
        return double((outline^b.outline).count())/double(outline.count()+b.outline.count());
    }

    // Compare 2,480 km sectors to distinguish broad changes in outline
    // from simply adding tiny islands and noise along the waterline.
    double broadDifference(const Profile& b) const {
        constexpr int block=8;
        double squared=0.;
        for (int j=0;j<n;j+=block) for (int i=0;i<n;i+=block) {
            int change=0;
            for (int y=0;y<block;++y) for (int x=0;x<block;++x) {
                const int id=(j+y)*n+i+x;
                change+=int(outline[id])-int(b.outline[id]);
            }
            const double area=double(change)/(block*block);
            squared+=area*area;
        }
        return std::sqrt(squared)/(n/block);
    }
};

TEST_CASE("headlands: ocean crossings shorten and large outlines vary independently of rotation") {
    double oldGap=0.,gap=0.,oldDifference=0.,difference=0.;
    int oldArea=0,area=0,closer=0,compared=0,changed=0,pairs=0,crossings=0,improved=0;
    int oldShortest=0,shortest=0;
    double oldBroad=0.,broad=0.;
    for (auto seed:{42,50,197}) {
        std::array<Profile,town::kRegionCount> before,after;
        const auto frames=town::planet(seed);
        for (const auto& frame:frames) {
            const auto world=town::province::terrainBase(frame);
            auto& a=before[frame.id];
            auto& b=after[frame.id];
            const auto along=-world.beachDir();
            const auto side=Point(-along.y,along.x);
            for (int j=0;j<n;++j) for (int i=0;i<n;++i) {
                const auto p=(Point(i,j)+.5-.5*n)*(2.*edge/n);
                if (established(world,p)>0.) a.include(i,j);
                if (world.shore(p)>0.) b.include(i,j);
                const auto q=(along*p.x+side*p.y)*1.42;
                a.outline[j*n+i]=established(world,q)>0.;
                b.outline[j*n+i]=world.shore(q)>0.;
            }
            oldArea+=a.land;
            area+=b.land;
            changed+=b.land>a.land;
        }
        for (const auto& f:frames) {
            for (unsigned j=0;j<f.id;++j) {
                oldDifference+=before[f.id].difference(before[j]);
                difference+=after[f.id].difference(after[j]);
                oldBroad+=before[f.id].broadDifference(before[j]);
                broad+=after[f.id].broadDifference(after[j]);
                ++pairs;
            }
            for (int k:{0,2}) {
                const auto delta=k ? Point(0.,2.*edge) : Point(2.*edge,0.);
                const auto next=town::locate(f,delta).region;
                int former=2*n,nowBest=2*n;
                for (int i=0;i<n;++i) {
                    const auto separation=[&](const auto& profiles) {
                        const int a=profiles[f.id].sides[k+1][i],b=profiles[next].sides[k][i];
                        return a==n || b==n ? 0 : a+b+1;
                    };
                    const int old=separation(before),now=separation(after);
                    if (now) nowBest=std::min(nowBest,now);
                    if (!old) continue;
                    former=std::min(former,old);
                    REQUIRE(now>0);
                    REQUIRE(now<=old);
                    closer+=now<old;
                    ++compared;
                    oldGap+=old;
                    gap+=now;
                }
                CHECK(former<2*n);
                CHECK(nowBest<=former);
                oldShortest+=former;
                shortest+=nowBest;
                improved+=nowBest<former;
                ++crossings;
            }
        }
    }
    const double km=2.*edge/(1000.*n*compared);
    MESSAGE("Across "<<compared<<" approaches, "<<closer<<" shorter, mean "<<oldGap*km<<" to "<<gap*km<<" km");
    const double scale=2.*edge/(1000.*n*crossings);
    MESSAGE("Shortest straight approaches "<<oldShortest*scale<<" to "<<shortest*scale<<
            " km, improved on "<<improved<<" of "<<crossings<<" crossings");
    MESSAGE("Land "<<oldArea<<" to "<<area<<" cells, grew on "<<changed<<" charts");
    MESSAGE("Mean normalized outline difference "<<oldDifference/pairs<<" to "<<difference/pairs);
    MESSAGE("Broad differences in regional land fraction "<<oldBroad/pairs<<" to "<<broad/pairs);
    CHECK(compared>1800);
    CHECK(changed>=24);
    CHECK(gap<oldGap*.9);
    CHECK(closer>compared/5);
    CHECK(shortest<oldShortest);
    CHECK(improved>crossings/4);
    CHECK(difference>oldDifference);
    CHECK(broad>oldBroad);
}

TEST_CASE("headlands: preserve the established starting coast for each climate") {
    for (auto seed:{42,50,197}) for (const auto& frame:town::planet(seed)) {
        const auto start=town::province::startingWindow(frame);
        const auto land=town::province::terrainBase(frame);
        CAPTURE(seed);
        CAPTURE(frame.id);
        CHECK(established(land,town::province::centre(start.province))>=50000.);
    }
}

TEST_CASE("headlands: settlements retain their shore across newly flanked straits") {
    using namespace town::province;
    int mixed=0,settled=0;
    for (const auto& frame:town::planet(42)) {
        const auto land=terrainBase(frame);
        for (int j=-38;j<=38 && mixed<25;++j) for (int i=-38;i<=38;++i) {
            const Key key{i,j};
            const auto p=centre(key);
            const auto old=established(land,p);
            if (old<=0. || old>100000.) continue;
            bool shared=false;
            for (double x:{-92000.,0.,92000.}) for (double y:{-92000.,0.,92000.}) {
                const auto q=p+Point(x,y);
                shared|=established(land,q)<0. && land.shore(q)>1.;
            }
            if (!shared) continue;
            auto sketch=survey(land,key,false);
            ++mixed;
            for (const auto& place:sketch.settlements) {
                ++settled;
                CHECK(established(land,place.centre)>0.);
            }
            if (mixed>=25) break;
        }
    }
    CAPTURE(mixed);
    CHECK(mixed>=8);
    CHECK(settled>=20);
}

TEST_CASE("headlands: the large city on the south cape keeps its province and airport") {
    using namespace town::province;
    const auto frame=town::planet(42).front();
    const auto land=terrainBase(frame);
    auto sketch=survey(land,{22,-37},false);
    const auto match=std::find_if(sketch.settlements.begin(),sketch.settlements.end(),[](auto& t){return t.catchment==1237343;});
    REQUIRE(match!=sketch.settlements.end());
    const auto& city=*match;
    CHECK(city.population==618671);
    CHECK(glm::distance(city.centre,Point(5723190.,-9715410.))<12.);
    CHECK(established(land,city.centre)<0.);
    std::vector<town::Airfield> fields;
    surveyFields(land,sketch,fields);
    CHECK(std::any_of(fields.begin(),fields.end(),[](auto& a){return !a.military;}));
}

TEST_CASE("headlands: roads and charted airports serve cities in the former ocean" * doctest::test_suite("full")) {
    using namespace town::province;
    for (const auto& frame:town::planet(42)) {
        const auto land=terrainBase(frame);
        for (int j=-38;j<=38;++j) for (int i=-38;i<=38;++i) {
            const Key key{i,j};
            const auto p=centre(key);
            if (established(land,p)>-250000. || land.shore(p)<168000.) continue;
            auto sketch=survey(land,key,false);
            const auto city=std::find_if(sketch.settlements.begin(),sketch.settlements.end(),
                                         [](auto& t){ return t.population>=60000; });
            if (city==sketch.settlements.end()) continue;
            std::vector<town::Airfield> fields;
            surveyFields(land,sketch,fields);
            const auto flight=std::find_if(fields.begin(),fields.end(),[](auto& a){return !a.military;});
            if (flight==fields.end()) continue;
            const auto gate=flight->gate();
            const auto local=around(frame,gate);
            MESSAGE("New city on chart "<<frame.id+1<<" in "<<i<<", "<<j<<" at "<<city->centre.x<<", "<<city->centre.y<<
                    ", population "<<city->population);
            const town::Plan plan(local);
            CHECK(established(land,city->centre)<0.);
            CHECK(established(land,gate)<0.);
            CHECK(plan.island().ground(gate)>0.);
            REQUIRE_FALSE(plan.roads().roads.empty());
            REQUIRE_FALSE(plan.towns().empty());
            const auto route=std::find_if(plan.airfields().begin(),plan.airfields().end(),
                                          [&](auto& a){return a.centre==flight->centre;});
            REQUIRE(route!=plan.airfields().end());
            CHECK(route->gate()==gate);
            const auto sheet=AtlasSheet::make(local,{gate,800.},{1280.,720.});
            CHECK(std::any_of(sheet.symbols.begin(),sheet.symbols.end(),[&](auto& field){return field.position==gate;}));
            return;
        }
    }
    FAIL("No city airport in the new coastal area");
}
}
