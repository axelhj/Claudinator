#include "quarry.hpp"
#include "gen/cell.hpp"
#include "gen/colliders.hpp"
#include "gen/far_terrain.hpp"
#include "gen/forest.hpp"
#include "gen/grass.hpp"
#include "gen/parking.hpp"
#include "gen/quarry_mesh.hpp"
#include "gen/quarry_works.hpp"
#include "gen/terrain_mesh.hpp"
#include "mesh_checks.hpp"
#include "map_quarries.hpp"
#include "map_relief.hpp"
#include "physics.hpp"
#include "province_survey.hpp"
#include "shared_plan.hpp"
#include "steering_scenarios.hpp"

#include <doctest.h>
#include <algorithm>
#include <cmath>

namespace {
using Point=glm::dvec2;
using Site=terrain::Quarry;

void drive(const terrain::Island& land,const Site& q) {
    gen::TerrainProbe terrain(land);
    double steepest=0.,roughest=0.,highest=0.,steepAt=0.;
    const auto check=[&](auto route,int steps) {
        auto a=route(0.);
        double h=terrain.height(a);
        for (int i=1;i<=steps;++i) {
            const auto b=route(double(i)/steps);
            const auto distance=glm::distance(b,a);
            const double next=terrain.height(b);
            const double grade=std::abs(land.ground(b)-land.ground(a))/distance;
            if (grade>steepest) steepest=grade,steepAt=glm::distance(q.gate(),b);
            roughest=std::max(roughest,std::abs(next-h)/distance);
            const auto side=Point(b.y-a.y,a.x-b.x)*(2.1/distance);
            highest=std::max(highest,std::abs(terrain.height(b+side)-terrain.height(b-side)));
            a=b;
            h=next;
        }
    };
    check([&](double t){return glm::mix(q.gate(),q.bend(0.),t);},82);
    check([&](double t){return q.bend(t);},50);
    check([&](double t){return q.ramp(t);},480);
    CAPTURE(steepAt);
    CAPTURE(steepest);
    CAPTURE(roughest);
    CAPTURE(highest);
    CHECK(steepest<.20);
    CHECK(roughest<.22);
    CHECK(highest<.50);
}

TEST_CASE("quarry: terraced excavation and drivable switch from the road to the floor cross cell edges") {
    terrain::Island island(42);
    island.setGroundProfile([](std::uint64_t,Point) {return 112.;});
    const Point c(2543615.9,-2027007.5);
    for (double yaw:{0.,.85,1.3,3.8}) {
        const Site q{42,c,{std::sin(yaw),std::cos(yaw)},145.,31.,112.,4.,4};
        island.setQuarries(std::make_shared<const terrain::Quarries>(std::vector<Site>{q}));
        REQUIRE(island.quarries());
        CHECK(island.ground(c)==q.floor());
        const auto image=town::mapRelief(island,65,260.,c);
        const auto centre=4*(65*32+32);
        CHECK(image[centre]>image[centre+1]);
        CHECK(image[0]<image[1]);
        CHECK(island.height(c)==112.);
        CHECK(island.groundBeforeRoadCuts(c)==112.);
        CHECK(island.ground(q.gate())==112.);
        CHECK(island.ground(c+Point(335.,0.))==112.);
        for (int i=0;i<200;++i) {
            const double t=double(i)/199.;
            const auto p=q.ramp(t);
            REQUIRE(island.quarries()->nearCell(grid::cellAt(p.x,p.y)));
            CHECK(island.ground(p)==doctest::Approx(q.rampHeight(t)));
        }
        // Count distinct level shelves along a radial section away from
        // the spiral. A smooth bowl does not leave any intermediate ones.
        unsigned levels=0;
        for (int r=0;r<156;++r) {
            const double d=(q.top-island.ground(q.world({-r*.64,-r*.768})))*q.benches/q.depth;
            const int n=int(std::lround(d));
            if (n>=0 && n<=q.benches && std::abs(n-d)<1.e-5) levels|=1u<<n;
        }
        CHECK(levels==31u);
        drive(island,q);
    }
}

TEST_CASE("quarry: a straight wedge in a flat crown opens directly onto the haul road") {
    terrain::Island island(42);
    island.setGroundProfile([](std::uint64_t,Point) {return 112.;});
    const Site q{42,{2543615.,-2027007.},{.6,.8},145.,31.,112.,4.,4,true};
    island.setQuarries(std::make_shared<const terrain::Quarries>(std::vector<Site>{q}));
    CHECK(gen::cellTerrainQuads(island,grid::cellAt(q.centre.x,q.centre.y),2)==64);
    for (double x:{-.26,0.,.26}) {
        const auto at=[&](double z) { return q.world(Point(x,z)*q.radius); };
        CHECK(island.ground(at(-.64))==q.top);
        CHECK(island.ground(at(.35))==q.top);
        CHECK(q.surface(at(.39),112.).face==1.f);
        CHECK(island.ground(at(.44))==q.top+q.depth);
        CHECK(island.ground(at(.63))==q.top+q.depth);
    }
    for (double t:{0.,.25,.5,.75,1.}) {
        CHECK(q.local(q.ramp(t)).x==doctest::Approx(-q.turn));
        CHECK(island.ground(q.ramp(t))==q.top);
    }
    drive(island,q);
}

TEST_CASE("quarry: jaw crusher, sorting belts and grain piles keep their silhouettes") {
    std::size_t previous=0;
    for (int lod:{0,1,2}) {
        std::vector<Vertex> mesh;
        gen::quarry::Works assets{MeshBuilder(mesh),lod,false};
        assets.plant(19);
        assets.stock(19);
        mesh_checks::checkValid(mesh,.3f);
        const auto count=[&](Material m) {
            return std::count_if(mesh.begin(),mesh.end(),[&](const auto& v){return v.material==std::uint32_t(m);});
        };
        CAPTURE(lod);
        MESSAGE((mesh.size()/3)<<" quarry equipment triangles at LOD "<<lod);
        CHECK(count(Material::Sand)>100);
        CHECK(count(Material::Rock)>100);
        CHECK(count(Material::CorrugatedSteel)>0);
        CHECK(count(Material::Aluminum)>0);
        CHECK(count(Material::Rubber)>0);
        const auto marked=[&](std::uint32_t id){
            return std::count_if(mesh.begin(),mesh.end(),[&](const auto& v){return v.windowId==id;});
        };
        CHECK(marked(gen::quarry::kFeed)==(lod<2 ? 36 : 0));
        CHECK(marked(gen::quarry::kDrop)==(lod<2 ? 120 : 0));
        if (previous) CHECK(mesh.size()<previous);
        previous=mesh.size();
    }
}

TEST_CASE("quarry: map starts at nearest works, follows the haul road and lands clear of traffic") {
    town::MapQuarries map;
    CHECK_FALSE(map.cycle({1.,3.}));
    const Site a{16,{10503.,639.},{1.,0.},123.,22.,84.,6.,3};
    const Site b{17,{803.,-539.},{0.,-1.},141.,28.,118.,6.,4};
    const terrain::Quarries field({a,b});
    map.load(&field);
    const auto player=b.centre+Point(36.,198.);
    const auto* first=map.cycle(player);
    REQUIRE(first);
    CHECK(first->seed==b.seed);
    const auto p=map.entry(b);
    CHECK(glm::distance(p,b.gate())>b.shoulder+10.);
    CHECK(b.surface(p,103.).height==doctest::Approx(b.top));
    CHECK(map.under(p,1.)==first);
    CHECK_FALSE(map.under(p,300.));
    CHECK_FALSE(map.under(p+Point(3.,16.),1.));
    auto last=b.gate();
    map.haulRoads(player,200.,[&](Point start,Point end) {
        CHECK(start==last);
        CHECK(glm::distance(start,end)<100.);
        last=end;
    });
    CHECK(last==b.ramp(1.));
    const auto* second=map.cycle(player);
    REQUIRE(second);
    CHECK(second->seed==a.seed);
    CHECK(map.cycle(player)==first);
}

const Site& closest(const town::Plan& plan) {
    const auto* all=plan.island().quarries();
    REQUIRE(all);
    const auto sites=all->all();
    REQUIRE_FALSE(sites.empty());
    const auto distance=[&](const Site& a){return glm::distance(a.gate(),plan.startCentre());};
    const auto& q=*std::min_element(sites.begin(),sites.end(),[&](const Site& a,const Site& b){
        return distance(a)<distance(b);
    });
    MESSAGE(sites.size()<<" sites, nearest gate "<<q.gate().x<<", "<<q.gate().y<<", "<<distance(q)<<" m away");
    return q;
}

void survey(const town::Plan& plan) {
    closest(plan);
    const auto& land=plan.island();
    for (const auto& q:land.quarries()->all()) {
        CAPTURE(q.centre.x);
        CAPTURE(q.centre.y);
        CAPTURE(q.seed);
        CHECK(q.radius>70.);
        CHECK(q.radius<200.);
        CHECK(q.depth>15.);
        CHECK(q.depth<50.);
        CHECK(q.floor()>0.);
        CHECK(land.ground(q.centre)==doctest::Approx(q.floor()));
        CHECK(land.groundBeforeRoadCuts(q.centre)>q.floor()+7.);
        CHECK_FALSE(plan.onAirfield(q.centre,q.reach()));
        CHECK_FALSE(plan.onHarbour(q.centre,q.reach()));
        CHECK_FALSE(plan.nearRail(q.centre,q.reach()));
        CHECK_FALSE(plan.waterReserved(q.centre,q.reach()));
        CHECK_FALSE(land.massif().reserves(q.centre,q.reach()));
        const auto p=q.gate();
        const double r=q.reach()+22.;
        const auto roads=plan.roadsNear(q.centre-r,q.centre+r);
        const auto pad=q.world({35.,-q.radius-37.});
        bool connected=false;
        for (auto ref:roads.roads) {
            const auto& road=*ref.road;
            bool approach=false;
            for (std::size_t i=1;i<road.pts.size();++i)
                if (town::segmentDistance(p,road.pts[i-1],road.pts[i])<.001) approach=true;
            if (approach) {
                CHECK_FALSE(road.highwayRoute());
                CHECK_FALSE(road.slip);
                connected=true;
                continue;
            }
            for (std::size_t i=1;i<road.pts.size();++i) {
                const auto a=road.pts[i-1],b=road.pts[i];
                if (town::segmentDistance(q.centre,a,b)>r) continue;
                for (auto at:{q.centre,pad,p})
                    CHECK(q.clearOf(town::closestOnSegment(at,a,b),road.halfCorridor()));
            }
        }
        CHECK(connected);
        drive(land,q);
    }
}

TEST_CASE("quarry: reference survey selects clear roadside sites" * doctest::test_suite("full")) {
    survey(plan42());
}

TEST_CASE("quarry: regional survey selects clear roadside sites" * doctest::test_suite("full")) {
    const auto home=town::province::startingWindow(town::planet(42).front());
    const town::Plan plan(home);
    survey(plan);
    const auto sites=plan.island().quarries()->all();
    const auto hills=std::count_if(sites.begin(),sites.end(),[](auto& q){return q.hillside;});
    CHECK(hills>=int(sites.size())/10);
    CHECK(hills*3<int(sites.size()));

    // Re-enter the starting area with its normal sparse survey. A cut
    // must keep its position and every bench as neighbours stream out.
    const auto area=town::province::startingArea(home);
    const town::Plan local(area);
    const auto* region=local.island().quarries();
    REQUIRE(region);
    const auto near=region->all();
    std::size_t n=0;
    for (const auto& q:plan.island().quarries()->all()) {
        if (!town::province::covers(area,q.centre)) continue;
        ++n;
        CAPTURE(q.gate().x);
        CAPTURE(q.gate().y);
        const auto it=std::find_if(near.begin(),near.end(),[&](const auto& a){return a.seed==q.seed;});
        REQUIRE(it!=near.end());
        CHECK(it->centre==q.centre);
        CHECK(it->inward==q.inward);
        CHECK(it->radius==q.radius);
        CHECK(it->hillside==q.hillside);
        CHECK(it->floor()==q.floor());
        for (int i=0;i<36;++i) {
            const auto p=q.ramp(double(i)/36.);
            CHECK(local.island().ground(p)==plan.island().ground(p));
        }
    }
    CHECK(n>0);
    CHECK(near.size()==n);
}

TEST_CASE("quarry: real terrain, distant cover and collision retain the industrial yard" * doctest::test_suite("full")) {
    const auto& plan=plan42();
    const auto& q=closest(plan);
    const auto pad=q.world({35.,-q.radius-37.});
    const auto yard=grid::cellAt(pad.x,pad.y);
    const auto pit=grid::cellAt(q.centre.x,q.centre.y);
    for (const auto at:{q.world({-13.,9.}),q.world({78.,-q.radius-48.})}) {
        const auto cell=grid::cellAt(at.x,at.y);
        const auto cars=gen::parkCars(plan,cell,{});
        CHECK(std::any_of(cars.begin(),cars.end(),[&](auto& car){
            return car.model==gen::Model::WheelLoader &&
                glm::distance(grid::cellOrigin(cell)+Point(car.pos.x,car.pos.z),at)<.01;
        }));
    }
    for (const auto cell:{pit,yard}) {
        const auto origin=grid::cellOrigin(cell);
        std::vector<gen::Plant> plants;
        gen::addForest(plants,plan,cell,0);
        gen::addGrass(plants,plan,cell,{},{});
        const auto inWorks=[&](const auto& p) {
            const auto at=origin+Point(p.pos.x,p.pos.z);
            return q.surface(at,p.pos.y).exposed>.5f;
        };
        CHECK(std::none_of(plants.begin(),plants.end(),inWorks));
        CHECK(gen::planCell(plan,cell).empty());
        for (int lod=0;lod<3;++lod) {
            const auto mesh=gen::generateCell(plan,cell,lod);
            bool graded=false,feathered=false,core=false;
            for (const auto& v:mesh) if (v.windowId==gen::kQuarryGround || v.windowId==gen::kQuarryCore) {
                if (v.windowId==gen::kQuarryCore) {
                    REQUIRE(v.uv.x==1.f);
                    core=true;
                }
                REQUIRE(v.material==std::uint32_t(Material::Ground));
                REQUIRE(v.uv.x>=0.f);
                REQUIRE(v.uv.x<=1.f);
                REQUIRE(v.uv.y>=0.f);
                REQUIRE(v.uv.y<=1.f);
                if (v.uv.y>.99f) graded=true;
                if (v.uv.x>.01f && v.uv.x<.99f) feathered=true;
            }
            CHECK(graded);
            CHECK(core);
            if (cell==yard) CHECK(feathered);
            CHECK(std::any_of(mesh.begin(),mesh.end(),[](const auto& v){
                return v.material==std::uint32_t(Material::Rock);
            }));
            CHECK(std::any_of(mesh.begin(),mesh.end(),[](const auto& v){
                return v.material==std::uint32_t(Material::Sand);
            }));
        }
    }
    const auto tile=glm::ivec2(glm::floor(pad/world::kFarTile[0]));
    const auto low=world::farTerrain(plan,{0,tile.x,tile.y});
    CHECK(std::any_of(low.begin(),low.end(),[](const auto& v){
        return v.material==std::uint32_t(Material::CorrugatedSteel);
    }));
    phys::World world;
    const auto colliders=gen::cellColliders(plan,yard);
    auto body=world.addStatic(colliders);
    const auto height=[&](Point local) {
        const auto p=pad+q.right()*local.x+q.inward*local.y;
        return world.groundBelow(p.x,p.y,q.top+24.,q.top-4.)-q.top;
    };
    CHECK(height({-2.,2.})>16.);
    CHECK(height({49.,10.})>17.);
    CHECK(height({29.4,8.3})>7.);
    CHECK(std::abs(height({-40.,4.}))<.35);
    world.remove(body);
}

// Exercise both lips of the road cut, the bend and terrain seams with
// actual wheel contacts and a delivery van. Steer to a point ahead on the
// surveyed centreline and let the powertrain handle the uphill return.
TEST_CASE("quarry: a delivery van can drive down to the working floor and back" * doctest::test_suite("full")) {
    const auto& plan=plan42();
    const auto& q=closest(plan);
    const auto lo=grid::cellAt(q.centre.x-q.reach(),q.centre.y-q.reach());
    const auto hi=grid::cellAt(q.centre.x+q.reach(),q.centre.y+q.reach());
    phys::World world;
    for (int z=lo.z;z<=hi.z;++z) for (int x=lo.x;x<=hi.x;++x) world.addStatic(gen::cellColliders(plan,{x,z}));
    std::vector<Point> route;
    for (int i=0;i<48;++i) route.push_back(glm::mix(q.gate(),q.bend(0.),double(i)/48));
    for (int i=0;i<32;++i) route.push_back(q.bend(double(i)/32));
    for (int i=0;i<=320;++i) route.push_back(q.ramp(double(i)/320));
    const auto spec=gen::carSpec(gen::Model::BoxVan);
    for (bool uphill:{false,true}) {
        if (uphill) std::reverse(route.begin(),route.end());
        const auto start=route.front(),d=route[1]-start;
        const double h=uphill ? q.floor() : q.top+.18;
        phys::Vehicle car(world,spec,{start.x,h+.22,start.y},float(std::atan2(d.x,d.y)));
        for (int i=0;i<48;++i) steering_test::step(world,car,{.brake=true});
        double worst=0.;
        float up=1.f;
        int flight=0;
        std::size_t next=0;
        for (int i=0;i<7200;++i) {
            const auto body=car.body(1);
            const auto pos=car.precisePosition();
            const Point p(pos.x,pos.z);
            while (next+1<route.size() && glm::distance(p,route[next+1])<glm::distance(p,route[next])) ++next;
            worst=std::max(worst,glm::distance(p,route[next]));
            if (next+1==route.size() || worst>6.) break;
            auto target=next;
            while (target+1<route.size() && glm::distance(p,route[target])<10.) ++target;
            const auto offset=route[target]-p;
            const double side=glm::dot(offset,Point(body[0].x,body[0].z));
            const auto steer=-std::atan2(2.*spec.wheelbase*side,glm::dot(offset,offset))/phys::Vehicle::kMaxSteer;
            const auto speed=car.forwardSpeed();
            steering_test::step(world,car,{.throttle=std::clamp(.24f*(8.f-speed),0.f,.85f),
                .steer=float(steer),.brake=speed>8.5f,.asphalt=false});
            up=std::min(up,body[1].y);
            if (!car.wheelsOnGround()) ++flight;
        }
        CAPTURE(uphill);
        CAPTURE(next);
        CAPTURE(worst);
        CAPTURE(flight);
        CHECK(next+1==route.size());
        CHECK(worst<2.8);
        CHECK(flight<8);
        CHECK(up>.93f);
    }
}
}
