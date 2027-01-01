#pragma once

#include "gen/junction_layout.hpp"
#include "gen/city_ground.hpp"
#include "gen/road_parts.hpp"
#include "gen/terrain_mesh.hpp"
#include "gen/vegetation.hpp"
#include "terrain_massif.hpp"
#include "mountain_handoffs.hpp"
#include "province_survey.hpp"
#include "ridge_landings.hpp"
#include "shared_plan.hpp"

#include <doctest.h>
#include <algorithm>
#include <cmath>
#include <cstdlib>

TEST_CASE("mountain roads: both shoulders meet the terrain between viaducts at least every 500 m") {
    const auto& plan=plan42();
    const auto& net=plan.roads();
    const auto& land=plan.island();
    gen::TerrainProbe terrain(land);
    double lowest=1.e7,tallest=0.,gap=0.,span=0.,gradeChange=0.;
    std::size_t bearings=0,transitions=0,cuts=0;
    for (std::size_t id=0;id<net.roads.size();++id) {
        const auto& r=net.roads[id];
        if (!town::mountainRoad(r)) continue;
        CAPTURE(id);
        if (town::engineeredPass(r)) {
            const auto& grade=r.profile().grade;
            for (std::size_t i=1;i+1<grade.size();++i)
                gradeChange=std::max(gradeChange,std::abs(grade[i+1]-2.*grade[i]+grade[i-1])/town::kGradeStep);
        }
        std::vector<glm::dvec2> spans;
        for (const auto& deck:net.viaducts) {
            if (deck.road!=id) continue;
            spans.emplace_back(deck.s0,deck.s1);
            span=std::max(span,deck.s1-deck.s0);
        }
        double arc=0.,last=0.;
        bool supported=true;
        for (std::size_t j=1;j<r.pts.size();++j) {
            const auto start=r.pts[j-1],axis=glm::normalize(r.pts[j]-start);
            const auto len=glm::distance(start,r.pts[j]);
            const glm::dvec2 shoulder(-axis.y*r.width*.5,axis.x*r.width*.5);
            for (double t=0.;t<len-1.e-6;t+=gen::kRoadPiece) {
                const double end=std::min(len,t+gen::kRoadPiece);
                const double s=arc+.5*(t+end);
                const auto centre=start+axis*(s-arc);
                const double surface=.5*(r.gradeAt(arc+t)+r.gradeAt(arc+end))+
                    gen::roadparts::liftOf(r.kind)+town::kLayerLift*r.layer;
                bool grounded=std::none_of(spans.begin(),spans.end(),[&](auto v){return s>=v.x && s<=v.y;});
                if (grounded && town::engineeredPass(r)) {
                    const auto high=land.groundBeforeRoadCuts(centre+shoulder);
                    const auto low=land.groundBeforeRoadCuts(centre-shoulder);
                    if (surface-std::min(high,low)>10.) {
                        // A substantial shelf must be attached to a slope
                        // within a road width, not an isolated earth mound.
                        const auto flank=shoulder*(8./glm::length(shoulder));
                        const double anchor=std::max({high,low,land.groundBeforeRoadCuts(centre),
                            land.groundBeforeRoadCuts(centre-flank),land.groundBeforeRoadCuts(centre+flank)});
                        CHECK(surface-anchor<10.);
                        ++cuts;
                    }
                }
                for (auto p:{centre-shoulder,centre,centre+shoulder}) {
                    const double exact=land.ground(p),drawn=terrain.height(p);
                    lowest=std::min(lowest,surface-std::max(exact,drawn));
                    const double rise=surface-std::min(exact,drawn);
                    if (grounded) tallest=std::max(tallest,rise);
                    if (rise>10.) grounded=false;
                    ++bearings;
                }
                if (grounded) {
                    gap=std::max(gap,s-last);
                    last=s;
                }
                transitions+=grounded!=supported;
                supported=grounded;
            }
            arc+=len;
        }
        gap=std::max(gap,arc-last);
    }
    MESSAGE(bearings," shoulder and centre heights, ",transitions," transitions, max span ",span,
            ", longest unsupported run ",gap,", highest bank ",tallest,", minimum clearance ",lowest);
    MESSAGE("Maximum change in grade over 4 m ",gradeChange);
    CHECK(gradeChange<.033);
    CHECK(cuts>=5);
    CHECK(transitions>=20);
    CHECK(lowest>0.);
    CHECK(tallest<=10.);
    CHECK(span>100.);
    CHECK(span<=500.);
    CHECK(gap<=500.);
}

TEST_CASE("mountain roads: a shelf is cut into a cliff, returns to natural ground and clears pier bearings") {
    terrain::Island land(42);
    land.setGroundProfile([](std::uint64_t,glm::dvec2 p){return 101.+p.y*4.;});
    town::RoadNet net;
    town::Road road{town::RoadKind::Collector,7.2,0.,-1,false,{},1,-1};
    for (int k=0;k<=60;++k) road.pts.emplace_back(k*4.,0.);
    town::surveyedPass(road,{101.,101.},{std::vector<float>(61,101.f),{}});
    net.roads.push_back(std::move(road));
    town::Viaduct span;
    span.road=0;
    span.s0=80.;
    span.s1=160.;
    net.viaducts.push_back(span);
    const auto cuts=town::roadCuts(net,land);
    const auto bed=[&](glm::dvec2 p){return cuts.apply(p,land.ground(p));};
    for (double x:{40.,80.,160.,200.}) {
        for (double side:{-3.6,0.,3.6}) {
            CHECK(bed({x,side})<101.);
            CHECK(bed({x,side})>99.);
        }
        CHECK(bed({x,-38.})==land.ground({x,-38.}));
    }
    CHECK(bed({120.,-3.6})==land.ground({120.,-3.6}));
    CHECK(bed({82.,-3.6})<101.-town::kDeckDepth-1.);
    CHECK(bed({158.,-3.6})<101.-town::kDeckDepth-1.);
}

TEST_CASE("mountain roads: a long aerial crossing turns into the flank instead of splitting at a fake landing") {
    namespace ridge=town::mountain::ridge;
    terrain::Island land(42);
    land.setGroundProfile([](std::uint64_t,glm::dvec2 p){return 58.+2.*p.y;});
    std::vector<glm::dvec2> original;
    for (int i=0;i<=224;++i) original.emplace_back(4.*i,0.);
    const auto frozen=[](const auto& points) {
        ridge::Grade grade;
        for (std::size_t i=1;i<points.size();++i)
            grade.arc.push_back(grade.arc.back()+glm::distance(points[i-1],points[i]));
        const auto n=std::size_t(std::ceil(grade.arc.back()/town::kGradeStep))+1;
        grade.profile.grade.assign(n,120.f);
        grade.minimum.assign(n,120.);
        return grade;
    };
    const auto before=frozen(original);
    const auto gaps=ridge::longSpans(ridge::supports(land,original,before));
    REQUIRE(gaps.size()==1);
    const auto shifted=ridge::embed(land,original,before,gaps);
    REQUIRE(shifted.size()>100);
    CHECK(shifted.front()==original.front());
    CHECK(shifted.back()==original.back());
    const auto after=frozen(shifted);
    const auto spans=ridge::supports(land,shifted,after);
    REQUIRE(spans.size()==2);
    CHECK(ridge::longSpans(spans).empty());
    CHECK(spans[1].s0-spans[0].s1>20.);
    CHECK(land.ground(shifted[shifted.size()/2])>120.);
    for (const auto& deck:spans) CHECK(deck.s1-deck.s0<500.);
    auto split=spans;
    split[1].s0=split[0].s1+3.;
    CHECK(ridge::longSpans(split).size()==1);
    land.setGroundProfile([](std::uint64_t,glm::dvec2){return 55.;});
    CHECK(ridge::embed(land,original,before,gaps).empty());
}

TEST_CASE("mountain roads: a graded mouth and an unsurveyed through road share crossfall across a cell seam") {
    using namespace gen::roadparts;
    using P=glm::dvec2;
    terrain::Island land(42);
    land.setGroundProfile([](std::uint64_t,P p){return 114.+.04*p.x+.02*p.y;});
    const P node(255.5,130.),x(1.,0.),u=glm::normalize(P(.6,.8));
    town::RoadNet net;
    net.roads.push_back({RoadKind::Collector,6.8,0.,-1,false,{node,node+u*50.,node+u*160.},1,-1});
    town::gradeMountainRoads(net,land,{{town::roadHeight(land,node),town::roadHeight(land,node+u*160.)}});
    net.roads.push_back({RoadKind::Arterial,8.,0.,-1,false,{node-x*150.,node,node+x*150.},0,-1});
    const auto& spur=net.roads[0];
    const auto& road=net.roads[1];
    const Near near{{&road,&spur},&net,{}};
    std::vector<Vertex> buffer;
    double reference=0.;
    const P wheel=node+P(1.9,1.3);
    for (int lod:{0,1,2}) for (int i:{0,1}) {
        const auto origin=grid::cellOrigin({i,0});
        Ctx c{land,{i,0},origin,lod,MeshBuilder(buffer)};
        const auto joins=junctionGrades(c,near,road);
        REQUIRE(joins.size()==1);
        const auto y=stripHeight(c,nullptr,nullptr,&joins,151.9,wheel,liftOf(road.kind));
        c.lod=0;
        const auto ramp=junctionGrades(c,near,spur);
        REQUIRE(ramp.size()==1);
        const auto z=stripHeight(c,&spur,nullptr,&ramp,glm::dot(wheel-node,u),wheel,liftOf(spur.kind));
        CHECK(y==doctest::Approx(z));
        if (reference) CHECK(y==doctest::Approx(reference));
        reference=y;
        CHECK(y>land.ground(wheel));
        JunctionLayout layout;
        layout.ranges={{&spur,0,0,0,0},{&road,0,0,0,0}};
        layout.discover(near,origin,{});
        const auto& mouths=layout.ranges[0].mouths.empty() ? layout.ranges[1].mouths : layout.ranges[0].mouths;
        REQUIRE(mouths.size()==1);
        CHECK(mouths.front().surveyed);
    }
}

namespace pass_test {

// A tyre spans joints in the road mesh. Sweep a short contact patch
// across both lanes at the sharpest bridge approaches in the survey.
inline void wheelTracks(const town::Plan& plan) {
    const auto& net=plan.roads();
    struct Bend { std::size_t road; double station,turn; };
    std::vector<Bend> bends;
    for (std::size_t id=0;id<net.roads.size();++id) {
        if (!town::engineeredPass(net.roads[id])) continue;
        const Route path(net.roads[id]);
        for (const auto& deck:net.viaducts) if (deck.road==id) {
            for (double s:{deck.s0,deck.s1}) {
                const auto a=path.at(s-6.),b=path.at(s),c=path.at(s+6.);
                bends.push_back({id,s,glm::length(glm::normalize(c-b)-glm::normalize(b-a))});
            }
        }
    }
    // A region with one isolated alpine span still has two real
    // abutments to exercise. Cover both ends of every available span.
    REQUIRE(bends.size()>=2);
    const auto count=std::min<std::size_t>(4,bends.size());
    std::partial_sort(bends.begin(),bends.begin()+count,bends.end(),[](auto a,auto b){return a.turn>b.turn;});
    for (std::size_t i=0;i<count;++i) {
        const auto [id,station,turn]=bends[i];
        CAPTURE(id); CAPTURE(station); CAPTURE(turn);
        const Route path(net.roads[id]);
        phys::World world;
        cells(path.at(station),24.,[&](grid::CellCoord cell){world.addStatic(gen::cellColliders(plan,cell));});
        world.step();
        for (double lane:{-2.85,-1.7,0.,1.7,2.85}) {
            CAPTURE(lane);
            double previous=0.;
            for (double ds=-10.;ds<=10.;ds+=.125) {
                const auto p=path.at(station+ds,lane);
                const auto h=path.height(station+ds);
                constexpr float radius=.11f;
                const double hit=world.sphereCast({p.x,h+1.5,p.y},{0,-1,0},3.f,radius);
                const double surface=h+1.5-hit-radius;
                REQUIRE(std::abs(surface-h)<.15);
                if (ds> -10.) REQUIRE(std::abs(surface-previous)<.06);
                previous=surface;
            }
        }
    }
}

// The local bench treatment is material only. In particular it must
// preserve the terrain triangles under the car and the bridge feet.
inline void gravel(const town::Plan& plan,glm::dvec2 p) {
    const auto cell=grid::cellAt(p.x,p.y);
    const gen::CityGround city(plan,cell);
    std::vector<Vertex> plain,marked;
    gen::addTerrain(plain,plan.island(),cell,0,nullptr,nullptr);
    gen::addTerrain(marked,plan.island(),cell,0,&city,nullptr);
    REQUIRE(plain.size()==marked.size());
    std::size_t changed=0,shifted=0;
    for (std::size_t i=0;i<plain.size();++i) {
        changed+=marked[i].uv.x>plain[i].uv.x;
        shifted+=marked[i].pos!=plain[i].pos;
    }
    CHECK(changed>0);
    CHECK(shifted==0);

    const auto& land=plan.island();
    const double surface=land.ground(p),natural=land.groundBeforeRoadCuts(p);
    std::vector<Vertex> buffer;
    gen::roadparts::Ctx context{land,cell,grid::cellOrigin(cell),0,MeshBuilder(buffer)};
    CHECK(context.bankUv(p,surface,true).x>.4f);
    CHECK(context.bankUv(p,surface,false).x==0.f);
    CHECK(context.bankUv(p,natural,true).x==0.f);
}

// Weight each height above the finished terrain by the length of road
// at that height. Measure excavations against the untouched hillside.
inline void relief(const town::Plan& plan,bool inspectSnow=false) {
    const auto& net=plan.roads();
    const auto& land=plan.island();
    double length=0.,bridged=0.,tall=0.,high=0.,cut=0.,peak=0.;
    std::size_t count=0;
    glm::dvec2 crest{},shelf{};
    double highestSoil=0.,depth=0.;
    for (std::size_t id=0;id<net.roads.size();++id) {
        const auto& road=net.roads[id];
        if (!town::engineeredPass(road)) continue;
        ++count;
        const Route path(road);
        std::vector<glm::dvec2> intervals;
        for (const auto& deck:net.viaducts)
            if (deck.road==id) intervals.emplace_back(deck.s0,deck.s1);
        std::sort(intervals.begin(),intervals.end(),[](auto a,auto b){return a.x<b.x;});
        double onDeck=0.,elevated=0.,radius=1.e7,fill=0.,slope=0.;
        for (auto span:intervals) {
            CHECK(span.y-span.x<460.01);
            onDeck+=span.y-span.x;
        }
        std::size_t span=0;
        for (std::size_t i=1;i<path.arc.size();++i) {
            const double a=path.arc[i-1],b=path.arc[i],s=(a+b)*.5;
            const auto p=(road.pts[i-1]+road.pts[i])*.5;
            const auto y=road.gradeAt(s);
            slope=std::max(slope,std::abs(road.gradeAt(b)-road.gradeAt(a))/(b-a));
            if (i>=2) {
                const auto x=road.pts[i-1]-road.pts[i-2],z=road.pts[i]-road.pts[i-1];
                const auto cross=std::abs(x.x*z.y-x.y*z.x);
                if (cross>1.e-9) radius=std::min(radius,glm::length(x+z)*glm::length(x)*glm::length(z)/(2.*cross));
            }
            while (span<intervals.size() && intervals[span].y<s) ++span;
            if (span<intervals.size() && intervals[span].x<s) {
                const double soil=land.ground(p),rise=y-soil;
                if (rise>12. && soil>highestSoil) {
                    highestSoil=soil;
                    crest=p;
                }
                peak=std::max(peak,rise);
                if (rise>25.) elevated+=b-a;
                if (rise>40.) high+=b-a;
            } else fill=std::max(fill,y-land.ground(p));
            const auto under=land.groundBeforeRoadCuts(p)-y;
            if (y>300. && under>depth) depth=under,shelf=p;
            if (under>25.) cut+=b-a;
        }
        CAPTURE(id);
        CHECK(fill<10.);
        CHECK(radius>24.);
        CHECK(slope<.2022);
        CHECK(onDeck<.25*path.arc.back());
        CHECK(elevated<.06*path.arc.back());
        length+=path.arc.back();
        bridged+=onDeck;
        tall+=elevated;
    }
    REQUIRE(count>=2);
    wheelTracks(plan);
    if (depth>10.) gravel(plan,shelf);
    if (inspectSnow) {
        REQUIRE(highestSoil>terrain::kAlpineGrassLimit+50.);
        const auto plants=gen::plantCell(plan,grid::cellAt(crest.x,crest.y),1);
        unsigned shrubs=0;
        for (const auto& group:plants.groups) if (gen::shrub(group.model))
            for (auto k=group.first;k<group.first+group.count;++k)
                shrubs+=plants.data[k].pos.y>terrain::kAlpineGrassLimit+50.;
        CHECK(shrubs==0);
    }
    MESSAGE(count," Alpine passes, ",length*.001," km, decks ",100.*bridged/length,
            "%, above 25 m ",100.*tall/length,"%, above 40 m ",100.*high/length,
            "%, excavations beyond 25 m ",100.*cut/length,"%, highest deck ",peak," m");
    CHECK(bridged<.14*length);
    CHECK(tall<.04*length);
    CHECK(high<.02*length);
    CHECK(cut<.07*length);
}
}

TEST_CASE("mountain roads: alpine contours save tall piers for ravines" * doctest::test_suite("full")) {
    pass_test::relief(plan42());
    const auto* count=std::getenv("TOWN_ALPINE_SURVEY");
    const int n=count ? std::clamp(std::atoi(count),1,12) : 1;
    for (int i=0;i<n;++i) {
        const auto seed=i<4 ? 42u : i<8 ? 7u : 29032u;
        const auto chart=town::planet(seed)[unsigned(i)%2];
        auto f=town::province::startingWindow(chart);
        if (i%4>=2) f=town::province::window(chart,f.province+town::province::Key{2,-1});
        CAPTURE(seed); CAPTURE(i);
        pass_test::relief(town::Plan(f),i==0);
    }
}
