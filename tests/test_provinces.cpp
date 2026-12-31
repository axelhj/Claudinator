#include "province_atlas.hpp"
#include "province_centres.hpp"
#include "ticket_destination.hpp"
#include "armoury_visit.hpp"
#include <thread>
#include "plan.hpp"
#include "road_components.hpp"
#include "gen/stop_clearance.hpp"
#include "missions/generate.hpp"
#include "weapons.hpp"
#include "vehicle_test.hpp"
#include "save_game.hpp"
#include "campaign.hpp"
#include "play.hpp"

#include <doctest.h>
#include <chrono>
#include <map>
#include <unordered_set>

namespace {
using namespace town::province;

TEST_CASE("regional planning combines lots and splits one in five market blocks into triangles") {
    checkProvinceCentres();
}

TEST_CASE("numbered airport tickets return to the same hub after crossing provinces") {
    for (auto index:{0u,town::kDesertRegion,town::kJungleRegion}) {
        const auto chart=town::planet(42)[index];
        const auto start=startingWindow(chart);
        const auto away=window(chart,start.province+Key(2,-3));
        const TicketDestination home{index,0,true,true};
        const TicketDestination terminal{index,0,true};
        const TicketDestination train{index,0};
        CHECK(home.local(chart));
        CHECK(home.local(start));
        CHECK_FALSE(home.local(away));
        CHECK(terminal.local(away));
        CHECK(train.local(away));
        CHECK_FALSE(home.local(town::planet(42)[(index+1)%town::kRegionCount]));
    }
}

TEST_CASE("regional planning shares surveyed road and rail gates in either build order") {
    static_assert(span==1024.*grid::kCellSize);
    int edges=0,trains=0,distinct=0;
    for (auto index:{0u,3u,town::kDesertRegion,town::kJungleRegion}) {
        auto frame=startingWindow(town::planet(42)[index]);
        CAPTURE(index);
        const auto land=terrainBase(frame);
        for (auto d:{Key{1,0},Key{0,-1},Key{-1,0},Key{0,1}}) {
            for (int i=-2;i<=2;++i) {
                const auto k=frame.province+d*i;
                const auto b=survey(land,k+d);
                const auto a=survey(land,k);
                const auto link=[&](auto& s,Point side) {
                    return std::find_if(s.outlets.begin(),s.outlets.end(),[&](auto& gate){return gate.outward==side;});
                };
                const auto near=link(a,Point(d)),far=link(b,-Point(d));
                REQUIRE((near==a.outlets.end())==(far==b.outlets.end()));
                if (near==a.outlets.end()) continue;
                CHECK(near->at==far->at);
                CHECK(near->rail==far->rail);
                CHECK(near->highway==far->highway);
                const auto q=near->at-centre(k);
                CHECK(glm::dot(q,Point(d))==span*.5);
                CHECK(land.ground(near->at)>2.);
                ++edges;
                trains+=near->rail;
                distinct+=std::abs(q.x)+std::abs(q.y)>span*.5+2000.;
            }
        }
    }
    CHECK(edges>35);
    CHECK(trains>16);
    CHECK(distinct>30);
}

TEST_CASE("regional planning distributes settlements and variable wilderness across each climate") {
    auto charts=town::planet(50);
    for (const auto& frame:charts) {
        const auto land=terrainBase(frame);
        const auto start=startingWindow(frame),again=startingWindow(frame);
        REQUIRE(start.province==again.province);
        const auto home=survey(land,start.province);
        REQUIRE(std::any_of(home.settlements.begin(),home.settlements.end(),[](auto& t){return t.population>=60000;}));
        int dry=0,wild=0,far=0;
        double low=1.,high=0.;
        for (int y=-38;y<=38;y+=2) for (int x=-38;x<=38;x+=2) {
            const Key key{x,y};
            const auto p=centre(key);
            if (land.shore(p)<500.) continue;
            ++dry;
            wild+=wilderness(land,p);
            const auto ratio=wildShare(land,key);
            low=std::min(low,ratio);
            high=std::max(high,ratio);
            if (glm::length(p)<3800000.) continue;
            auto sketch=survey(land,key,false);
            std::vector<town::Airfield> fields;
            surveyFields(land,sketch,fields);
            far+=!fields.empty();
            for (auto& f:fields) {
                CHECK(cell(f.centre)==key);
                CHECK(land.shore(f.centre)>0.);
            }
        }
        CAPTURE(frame.id);
        CAPTURE(dry);
        CAPTURE(wild);
        CAPTURE(far);
        REQUIRE(dry>110);
        if (frame.desert() || frame.jungle()) CHECK(far>18);
        else CHECK(far>65);
        CHECK(high-low>.35);
        if (frame.jungle() || frame.desert()) CHECK(double(wild)/dry>.57);
        else {
            CHECK(double(wild)/dry>.39);
            CHECK(double(wild)/dry<.61);
        }
    }
}

TEST_CASE("regional planning leaves long gaps between airports in jungles and deserts") {
    for (auto seed:{42,50}) {
        double baseline=0.;
        for (auto id:{0u,town::kDesertRegion,town::kJungleRegion}) {
            CAPTURE(seed);
            CAPTURE(id);
            const auto frame=town::planet(seed)[id];
            const auto land=terrainBase(frame);
            const auto start=startingWindow(frame);
            auto first=survey(land,start.province,false);
            std::vector<town::Airfield> gates;
            surveyFields(land,first,gates);
            REQUIRE(std::any_of(gates.begin(),gates.end(),[](auto& a){return !a.military;}));
            int dry=0,civil=0,all=0,village=0;
            for (int z=-39;z<=39;++z) for (int x=-39;x<=39;++x) {
                const Key k{x,z};
                dry+=land.shore(centre(k))>0.;
                auto area=survey(land,k,false);
                gates.clear();
                surveyFields(land,area,gates);
                all+=int(gates.size());
                const bool small=std::none_of(area.settlements.begin(),area.settlements.end(),
                    [](auto& t){return t.population>=3000;});
                for (auto& f:gates) if (!f.military) ++civil,village+=small;
            }
            CAPTURE(civil);
            CAPTURE(dry);
            if (!id) { baseline=double(civil)/dry; continue; }
            CHECK(double(civil)/dry>baseline*.075);
            CHECK(double(civil)/dry<baseline*.13);
            CHECK(double(all)/dry<baseline*.16);
            CHECK(village<civil/20);
        }
    }
}

TEST_CASE("regional planning reaches the outer seas without slicing islands along chart edges") {
    constexpr double rim=.5*town::kChartSpan;
    for (auto seed:{42,50}) {
        int satellites=0;
        for (auto& f:town::planet(seed)) {
            const auto land=terrainBase(f);
            for (int i=-128;i<=128;++i) {
                double d=i*(rim/128.);
                for (double edge:{-rim,rim}) {
                    CHECK(land.shore({edge,d})<0.);
                    CHECK(land.shore({d,edge})<0.);
                }
            }
            for (int y=-39;y<=39;y+=2) for (int x=-39;x<=39;x+=2) {
                const auto p=centre({x,y});
                if (glm::length(p)>rim && land.shore(p)>2000.) ++satellites;
            }
        }
        CHECK(satellites>10);
    }
}

TEST_CASE("regional planning uses the same real airfields for the large map and street plans") {
    auto f=startingWindow(town::planet(42)[0]);
    const Point size{1280.,720.};
    const auto position=centre(f.province);
    town::atlas::Camera camera{position,400.};
    auto sheet=AtlasSheet::make(f,camera,size);
    CHECK(sheet.covers(camera,size));
    std::vector<town::Airfield> fields;
    const auto towns=windowSurvey(terrainBase(f),f.province,fields);
    REQUIRE(towns.size()==9);
    REQUIRE(!towns[4].airfields.empty());
    for (int i:towns[4].airfields) if (!fields[i].military)
        CHECK(std::any_of(sheet.symbols.begin(),sheet.symbols.end(),[&](auto& m){return m.position==fields[i].gate();}));
    CHECK_FALSE(leaving(f,position+Point(span*.5+500.,0.)));
    CHECK(localDestination(f,town::locate(f,position+Point(span,0.))));
    CHECK_FALSE(leaving(f,position+Point(fullReach-10.,0.)));
    const auto out=position+Point(fullReach+10.,0.);
    CHECK(leaving(f,out));
    const auto click=town::locate(f,out);
    CHECK_FALSE(localDestination(f,click));
    CHECK(localDestination(around(f,out),click));
    camera.fit(f,size);
    CHECK_FALSE(sheet.covers(camera,size));
    sheet=AtlasSheet::make(f,camera,size);
    CHECK(sheet.covers(camera,size));
    std::unordered_set<unsigned> charts;
    for (auto& symbol:sheet.symbols) {
        auto point=town::locate(f,symbol.position);
        charts.insert(point.region);
        CHECK(terrainBase(town::planet(42)[point.region]).shore(point.local)>0.);
    }
    CHECK(charts.size()==town::kRegionCount);
}

TEST_CASE("regional planning restores steering and rolling speed into another physics world") {
    for (const auto model:{gen::Model::Sedan,gen::Model::SuperBike}) {
        phys::World road,other;
        vehicle_test::floor(road);
        vehicle_test::floor(other);
        phys::Vehicle a(road,gen::carSpec(model),{1.,.4,-130.},0);
        vehicle_test::run(road,a,{},.6f);
        vehicle_test::run(road,a,{.throttle=1.f,.keys=true},3.5f);
        vehicle_test::run(road,a,{.throttle=.76f,.steer=.38f,.keys=true},.2f);
        REQUIRE(a.forwardSpeed()>9.f);
        phys::Vehicle b(other,a.spec(),a.precisePosition(),0);
        b.resume(a);
        CHECK(b.precisePosition()==a.precisePosition());
        CHECK(b.velocity()==a.velocity());
        CHECK(b.steering()==a.steering());
        CHECK(b.gear()==a.gear());
        CHECK(b.rpm()==a.rpm());
        vehicle_test::run(other,b,{.throttle=.76f,.steer=.38f,.keys=true},.13f);
        CHECK(b.forwardSpeed()>a.forwardSpeed()*.94f);
        CHECK_FALSE(b.bikeDown());
    }
}

TEST_CASE("regional planning an ocean window can hand off destruction without a city or airport") {
    const auto f=window(town::planet(42)[0],{38,38});
    const town::Plan a(f),b(window(f,{39,38}));
    CHECK(a.towns().empty());
    CHECK(a.airfields().empty());
    CHECK(missions::generateMissions(a).empty());
    const auto directory=std::filesystem::temp_directory_path()/
        ("regional-state-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    auto home=saves::location(directory,a),next=saves::location(directory,b);
    REQUIRE(home.window!=next.window);
    REQUIRE(home.fingerprint==next.fingerprint);
    REQUIRE(home.file==next.file);
    const grid::CellCoord at{38760,38812};
    {
        Play before(a,nullptr),after(b,nullptr);
        battle::Campaign first(a),second(b);
        WorldSave prior(directory,a,before,first),arrival(directory,b,after,second);
        prior.tick(.1,712.);
        before.fires().breakDisplay(at,1);
        arrival.handoff(prior);
        REQUIRE(after.fires().changes(at)!=nullptr);
        CHECK(after.fires().changes(at)->showroomGlass==2);
        arrival.tick(.1,720.);
        REQUIRE(arrival.flush());
    }
    saves::Snapshot loaded;
    CHECK(saves::read(home,loaded)==saves::Result::Loaded);
    REQUIRE(loaded.cells.size()==1);
    CHECK(loaded.cells.front().damage.showroomGlass==2);
    CHECK(loaded.clock.daylight==720.);
    CHECK(loaded.hasCampaign);
    auto elsewhere=next;
    elsewhere.window=grid::pack(4,5);
    REQUIRE(saves::read(elsewhere,loaded)==saves::Result::Loaded);
    CHECK_FALSE(loaded.hasCampaign);
    CHECK(loaded.cells.size()==1);
    std::filesystem::remove(home.file);
    std::filesystem::remove(directory);
}

TEST_CASE("regional planning seed 42 puts gameplay in an ordinary reachable city" * doctest::test_suite("full")) {
    const auto start=startingWindow(town::planet(42)[0]);
    town::Plan plan(start);
    REQUIRE(plan.towns().size()>30);
    REQUIRE(plan.airfields().size()>4);
    REQUIRE(plan.towns()[plan.starterTown()].city);
    CHECK(cell(plan.startCentre())==start.province);
    const auto site=weapons::starter(plan);
    REQUIRE(site);
    CHECK(glm::distance(site->spawn,plan.startCentre())<1700.);
    CHECK(missions::generateMissions(plan).size()==missions::kMissions);
    CHECK_FALSE(plan.showrooms().empty());
    CHECK_FALSE(plan.studios().empty());
    {
        auto visit=weapons::shop::sample(plan);
        REQUIRE(visit);
        const auto q=visit->approach();
        REQUIRE(cell({q.x,q.z})==start.province);
        Play play(plan,nullptr);
        Camera camera;
        play.spawn({q.x,q.z},std::atan2(visit->site.front.x,-visit->site.front.y));
        for (int i=0;i<6000 && !play.settled();++i) {
            play.update({},{},1.f/60.f,camera);
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        REQUIRE(play.settled());
        for (int i=0;i<630;++i) {
            phys::PlayerInput step;
            if (visit->walk(play.travelPosition(),step)) break;
            play.update(step,{},1.f/60.f,camera);
        }
        REQUIRE(play.inArmoury(true));
        CHECK(play.buyWeapon(weapons::Id::Pistol));
    }
    int motorways=0,arterials=0,visited=0;
    for (const auto& stop:plan.stops()) {
        REQUIRE(stop.road<plan.roads().roads.size());
        const auto& road=plan.roads().roads[stop.road];
        REQUIRE(stop.segment>0);
        REQUIRE(stop.segment<road.pts.size());
        CHECK(road.continental);
        CHECK_FALSE(plan.island().reservesWater(stop.centre,40.));
        CHECK_FALSE(plan.nearRail(stop.centre,36.));
        CHECK_FALSE(plan.onAirfield(stop.centre,44.));
        for (auto h:stop.joins) CHECK(std::abs(h)<=1.1f);
        if (road.kind==town::RoadKind::Highway) ++motorways;
        else if (road.kind==town::RoadKind::Arterial) ++arterials;
        if (visited<3 && gen::stopClear(plan,stop,grid::cellAt(stop.centre.x,stop.centre.y))) ++visited;
    }
    CHECK(motorways>=10);
    CHECK(arterials>=20);
    CHECK(visited==3);
    town::RoadComponents routes(plan.roads());
    for (const auto& field:plan.airfields()) {
        CHECK(routes.rootAt(field.gate()).has_value());
        CHECK(plan.onAirfield(field.centre));
        CHECK(plan.island().ground(field.centre)==doctest::Approx(field.height));
    }
}

TEST_CASE("regional planning keeps basins, streams and roadside services on an eastward drive" *
          doctest::test_suite("full")) {
    const auto a=startingWindow(town::planet(42)[0]), b=window(a,a.province+Key(1,0));
    const auto shared=[&](Point p){return covers(a,p,3200.) && covers(b,p,3200.);};
    using Feature=std::tuple<int,double,double>;
    using Geometry=std::array<double,5>;
    const auto collect=[&](auto frame) {
        town::Plan plan(frame);
        const auto& land=plan.island();
        std::map<Feature,Geometry> result;
        int lakes=0,large=0,services=0;
        double riverKm=0.;
        for (auto& pond:land.ponds().all()) {
            const auto p=pond.centre;
            if (!shared(p)) continue;
            result[{0,p.x,p.y}]={pond.half.x,pond.half.y,pond.bend,pond.surface,pond.islet};
            ++lakes;
            large+=pond.half.x>=490.;
        }
        for (auto& reach:land.watershed().reaches()) {
            const auto p=reach.from.position,q=reach.to.position;
            if (!shared(p)) continue;
            result[{1,p.x,p.y}]={q.x,q.y,reach.from.surface,reach.to.surface,reach.from.halfWidth};
            const double length=glm::distance(p,q);
            if (length<100.) continue;
            riverKm+=length/1000.;
            const auto mid=(p+q)*.5;
            CHECK(reach.to.surface<reach.from.surface);
            CHECK(land.ground(mid)<.5*(reach.from.surface+reach.to.surface));
            CHECK_FALSE(plan.nearRail(mid,40.));
            CHECK_FALSE(plan.onAirfield(mid,60.));
        }
        for (auto& stop:plan.stops()) {
            const auto p=stop.centre;
            if (!shared(p)) continue;
            result[{2,p.x,p.y}]={stop.front.x,stop.front.y,stop.base,stop.footing,stop.joins[1]};
            ++services;
        }
        CHECK(lakes>500);
        CHECK(large>30);
        CHECK(riverKm>15.);
        CHECK(services>40);
        return result;
    };
    const auto before=collect(a);
    const auto after=collect(b);
    CHECK(before.size()==after.size());
    for (auto& [key,shape]:before) {
        const auto it=after.find(key);
        if (it==after.end() || it->second!=shape) {
            CAPTURE(std::get<0>(key));
            CAPTURE(std::get<1>(key));
            CAPTURE(std::get<2>(key));
            REQUIRE(it!=after.end());
            REQUIRE(it->second==shape);
        }
    }
}
}
#include "valley_relief.hpp"
