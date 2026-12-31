#pragma once

#include "traffic_loop.hpp"
#include "esplanade_clearance.hpp"

namespace esplanade_test {

// Inspect the final asphalt triangles, including changes made by
// nearby junctions. A line crossing a crown must not sink into the road.
double stripeHeight(const std::vector<Vertex>& mesh,glm::dvec3 centre) {
    double height=-1.e6;
    for (std::size_t i=0;i+2<mesh.size();i+=3) {
        if (mesh[i].material!=std::uint32_t(Material::Asphalt)) continue;
        const glm::dvec3 a=mesh[i].pos;
        if (std::abs(a.x-centre.x)>4. || std::abs(a.z-centre.z)>4.) continue;
        const glm::dvec3 b=mesh[i+1].pos,c=mesh[i+2].pos;
        const auto twice=glm::cross(b-a,c-a).y;
        if (twice<1.e-7) continue;
        const auto u=glm::cross(centre-a,c-a).y/twice,v=glm::cross(b-a,centre-a).y/twice;
        if (u<-.0002 || v<-.0002 || u+v>1.0002) continue;
        height=std::max(height,a.y+u*(b.y-a.y)+v*(c.y-a.y));
    }
    return centre.y-height;
}

void checkRoutes(const town::Plan& plan,const Block& b) {
    const auto mid=b.at(.5*b.length,0.);
    const auto view=plan.roadsNear(mid-125.,mid+125.);
    const auto traffic=traffic::buildLanes(plan,&view);
    const auto paths=crowd::buildSidewalks(plan,&view);
    const double lane=b.travel();
    REQUIRE(traffic.acrossMedian(b.at(4.,lane),b.at(4.,-lane)));
    if (b.curb) REQUIRE(traffic.acrossMedian(b.at(4.,lane),b.at(4.,12.)));
    CHECK_FALSE(traffic.acrossMedian(b.at(4.,lane),b.at(b.length-4.,lane)));
    CHECK_FALSE(traffic.acrossMedian(b.at(-4.,lane),b.at(-4.,-lane)));
    int lanes=0,walks=0;
    for (bool walking:{true,false}) {
        const auto& g=walking ? paths : traffic;
        for (const auto& l:g.lanes) {
            if (l.pts.empty()) continue;
            const auto distance=glm::distance(l.pts.front(),mid);
            if (distance>l.length()+b.length*.5+16.) continue;
            bool centre=false;
            for (double s=0.;s<l.length();s+=.45) {
                const auto p=l.point(s)-b.from;
                const double t=glm::dot(p,b.forward);
                if (t<=0. || t>=b.length) continue;
                const double d=std::abs(glm::dot(p,b.right));
                if (d>=width*.5+3.) continue;
                CAPTURE(t);
                CAPTURE(d);
                CAPTURE(l.link);
                CAPTURE(walking);
                if (walking && d<walk) {
                    REQUIRE_FALSE(l.crossing);
                    REQUIRE(d<walk-.32);
                    centre=true;
                } else if (walking) REQUIRE(d>=width*.5);
                else {
                    REQUIRE(d>=(b.curb ? hedge : verge)+.93);
                    if (b.curb) REQUIRE(d<curbEntry-.93);
                }
                if (!walking && d<width*.5) centre=true;
            }
            if (!centre) continue;
            if (walking) ++walks;
            else ++lanes;
        }
    }
    CHECK(lanes>=2);
    CHECK(walks>=2);
}

TEST_CASE("esplanades: outside rows put trees at the sidewalk and open their bays toward traffic") {
    std::array<int,5> styles{};
    for (int i=0;i<80;++i) {
        const Point start(712114.29+501.*i,1830423.23);
        const auto end=start+Point(-.8,.6)*(51.2+i);
        auto r=road(start,end);
        r.hood=2;
        REQUIRE(curbside(r));
        const Block b(start,end,curbside(r));
        const auto lane=travel(r);
        CHECK(lane==b.travel());
        for (const int side:{1,-1}) {
            const Row row=b.row(side);
            REQUIRE(row.parking());
            ++styles[int(row.style)];
            CHECK(paved(r,b.at(b.length*.5,lane*side)));
            CHECK(paved(r,b.at(.48*b.length,0.)));
            CHECK(paved(r,b.at(-1.6,4.*side)));
            CHECK_FALSE(paved(r,b.at(.48*b.length,2.*side)));
            for (int j=0;j<=row.groups();++j)
                CHECK_FALSE(paved(r,b.at(row.tree(j),row.treeLine()*side)));
            const auto beam=std::cos(row.angle()),depth=std::sin(row.angle());
            for (int g=0;g<row.groups();++g) {
                const auto stalls=row.stalls(g);
                CHECK(stalls.count>0);
                for (int n=0;n<stalls.count;++n) {
                    const double centre=stalls.at(n);
                    for (double dx:{-1.08,1.08}) for (double dz:{-2.7,2.7}) {
                        const double t=centre+dz*beam-dx*depth;
                        const double d=stalls.depth+dz*depth+dx*beam;
                        CHECK(d>curbEntry+.1);
                        CHECK(d<width*.5-.1);
                        CHECK(t>row.start(g)+.37);
                        CHECK(t<row.end(g)-.37);
                        CHECK(paved(r,b.at(t,d*side)));
                    }
                }
            }
        }
    }
    for (int i=1;i<=4;++i) CHECK(styles[i]>8);
}

TEST_CASE("esplanades: keep an oblique spur ending in a garden clear of planting") {
    town::RoadNet local;
    auto avenue=road({-120.,0.},{0.,0.});
    avenue.pts.push_back({100.,0.});
    avenue.pts.push_back({200.,0.});
    town::Road spur{town::RoadKind::Street,9.,3.,1,true,{{110.,-37.},{57.,-5.3}}};
    town::Road across{town::RoadKind::Street,11.,3.,1,false,{{100.,-56.},{100.,0.},{100.,68.}}};
    local.roads={avenue,spur,across};
    clearApproaches(local,{});
    REQUIRE(local.roads.size()==5);
    CHECK(local.roads[1].pts==spur.pts);
    CHECK(local.roads[2].pts==across.pts);
    CHECK(divided(local.roads[0]));
    CHECK_FALSE(divided(local.roads[3]));
    CHECK(divided(local.roads[4]));
    CHECK(local.roads[0].pts.back()==local.roads[3].pts.front());
    CHECK(local.roads[3].pts.back()==local.roads[4].pts.front());
}

inline void checkPursuit(bool outside) {
    auto r=road({20.,200.},{140.,200.});
    if (outside) r.hood=2;
    const auto lane=travel(r);
    town::RoadView view;
    view.roads.push_back({&r,0});
    const auto g=traffic::buildLanes(plan42(),&view);
    REQUIRE(g.medians.size()==(outside ? 3 : 1));
    const auto& l=g.lanes[0];
    const auto take=[&](double s,Point goal,float speed) {
        traffic::Driver driver(g,0,s,2.7f,44);
        traffic::Sense in;
        in.pos=l.point(s);
        in.forward=l.dir(s);
        in.speed=speed;
        driver.chase(goal);
        return driver.update(in,phys::World::kStep);
    };
    for (double across:{200.,200.-lane}) {
        const auto stop=take(58.,{85.,across},17.f);
        CHECK(stop.brake);
        CHECK(stop.steer==0.f);
        const auto creep=take(58.,{85.,across},2.f);
        CHECK_FALSE(creep.brake);
        CHECK(std::abs(creep.steer)>.2f);
        CHECK(creep.throttle>0.f);
        CHECK(creep.throttle<.8f);
    }
    if (outside) {
        const auto bay=take(58.,{85.,212.},17.f);
        CHECK(bay.brake);
        CHECK(bay.steer==0.f);
    }
    const auto gap=take(112.,{128.,200.-lane},8.f);
    CHECK_FALSE(gap.brake);
    CHECK(std::abs(gap.steer)>.2f);
    const auto onward=take(58.,{108.,200.+lane},8.f);
    CHECK_FALSE(onward.brake);
    CHECK(onward.throttle>.95f);
}

TEST_CASE("esplanades: pursuit brakes before steering into a planted median or outside parking") {
    checkPursuit(false);
    checkPursuit(true);
}

inline void checkTraffic(bool outside) {
    auto along=road({-64.,-64.},{64.,-64.});
    auto north=road({64.,64.},{-64.,64.});
    if (outside) north.hood=along.hood=2;
    const double inside=outside ? hedge : verge;
    town::Road east{town::RoadKind::Street,9.,3.,0,false,{{64.,-64.},{64.,64.}}};
    town::Road west{town::RoadKind::Street,9.,3.,0,false,{{-64.,64.},{-64.,-64.}}};
    town::RoadView view;
    view.roads={{&along,0},{&east,1},{&north,2},{&west,3}};
    const auto g=traffic::buildLanes(plan42(),&view);
    REQUIRE(g.lanes.size()==16);
    const auto spec=gen::carSpec(gen::Model::Sedan);
    for (int initial:{0,1}) {
        CAPTURE(initial);
        phys::World w;
        flatJunctions(w);
        const auto start=g.lanes[initial].point(5.),dir=g.lanes[initial].dir(5.);
        phys::Vehicle car(w,spec,{start.x,.1,start.y},float(std::atan2(dir.x,dir.y)));
        traffic::Driver driver(g,initial,5.,spec.wheelbase,7);
        int transitions=0,previous=initial;
        double nearest=30.;
        for (int i=0;i<60*90;++i) {
            const auto in=sense(car);
            car.drive(driver.update(in,phys::World::kStep),phys::World::kStep);
            w.step();
            car.afterStep();
            REQUIRE(driver.state()==traffic::DriverState::Cruise);
            if (driver.lane()!=previous) ++transitions,previous=driver.lane();
            const auto forward=Point(in.forward);
            for (double length:{-2.4,2.4}) for (double beam:{-.96,.96}) {
                const auto p=Point(in.pos)+forward*length+Point(-forward.y,forward.x)*beam;
                if (std::abs(p.x)<64.-setback) {
                    const auto d=std::abs(std::abs(p.y)-64.);
                    nearest=std::min(nearest,d-inside);
                    if (outside) nearest=std::min(nearest,curbEntry-d);
                }
            }
        }
        MESSAGE("passed ",transitions," transitions with minimum island clearance ",nearest," m");
        CHECK(transitions>=9);
        CHECK(nearest>0.);
    }
}

TEST_CASE("esplanades: simulated traffic keeps off the gardens through both turning directions") {
    checkTraffic(false);
    checkTraffic(true);
}

}
