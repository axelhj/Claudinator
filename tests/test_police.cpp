#include "police/duty.hpp"
#include "police/dispatch.hpp"
#include "police/valuation.hpp"
#include "save_data.hpp"

#include <doctest.h>

using namespace police;

TEST_CASE("police: witnesses report after three minutes only if still able to call") {
    Record r;
    r.offence({50,60},500,500,12,false);
    r.advance(1.);
    r.offence({160,260},1000,1000,3,false);
    r.incapacitated(12);
    r.advance(179.99);
    CHECK(r.wanted().level==0);
    CHECK(r.history().total==1500);
    r.advance(.01);
    CHECK(r.wanted().level==1);
    CHECK(r.wanted().centre==glm::dvec2(160,260));
    CHECK(r.wanted().radius==doctest::Approx(perimeter(1000)));
    CHECK(r.wanted().contains({260,260}));
    CHECK_FALSE(r.wanted().contains({270,260}));
    r.incapacitated(3);
    CHECK(r.wanted().level==1);
    r.advance(600.);
    CHECK(r.wanted().radius==doctest::Approx(perimeter(1000)/2.));
    r.advance(600.);
    CHECK(r.wanted().level==0);
    CHECK(r.wanted().radius==0.);
    CHECK(r.history().spawn==1500);
}

TEST_CASE("police: an automatic report bypasses delay, small burst reports aggregate by witness") {
    Record r;
    r.offence({1,1},0,50,0,false);
    r.offence({20,20},2000,2000,0,false);
    r.offence({1,1},3000,3000,2,false);
    r.offence({210,190},4000,4000,0,false);
    CHECK(r.history().pending.size()==3);
    r.advance(1.);
    r.offence({2,3},kSmallLimit,kSmallLimit,2,true);
    CHECK(r.wanted().level==1);
    r.incapacitated(2);
    r.advance(180.);
    CHECK(r.wanted().level==2);
    r.offence({22,13},kScramLimit,kScramLimit,0,true);
    CHECK(r.wanted().level==3);
    CHECK(r.history().spawn==kScramLimit+kSmallLimit+9000);
    r.advance(1199.);
    CHECK(r.wanted().level==1);
    r.offence({},0,50,0,false);
    r.subdued();
    CHECK(r.wanted().level==0);
    CHECK(r.history().spawn==0);
    r.advance(1200.);
    CHECK(r.history().total==kScramLimit+kSmallLimit+9000);
    CHECK(r.wanted().level==0);
    CHECK(r.history().pending.empty());
}

TEST_CASE("police: seven billion saturates the perimeter at ten thousand kilometres") {
    CHECK(perimeter(0)==100.);
    CHECK(perimeter(kMaxPerimeterLoss/2)==doctest::Approx(5'000'050.));
    CHECK(perimeter(kMaxPerimeterLoss)==10'000'000.);
    CHECK(perimeter(2*kMaxPerimeterLoss)==10'000'000.);
    CHECK(severity(0)==0);
    CHECK(severity(kSmallLimit)==1);
    CHECK(severity(kSmallLimit+1)==2);
    CHECK(severity(kScramLimit-1)==2);
    CHECK(severity(kScramLimit)==3);
    Record r;
    r.offence({},10,10,0,false);
    r.advance(180.+1200.);
    CHECK(r.wanted().level==0);
    CHECK(r.history().active.empty());
}

TEST_CASE("police: a home and a steel floor each cost one hundred thousand for 240 cubic metres") {
    gen::Placement p;
    p.footprint={{-4,-5},{4,5}};
    p.apartments=1;
    const auto home=Property::at(p,town::District::Suburb);
    fire::Structure s;
    CHECK(home.cost(nullptr)==0);
    CHECK(home.cost(&s)==0);
    s.stage=fire::Stage::Rubble;
    CHECK(home.cost(&s)==100'000);
    CHECK(Property::at(p,town::District::Upscale).cost(&s)>100'000);
    p.apartments=0;
    CHECK(Property::at(p,town::District::Suburb).cost(&s)==140'000);
    s={};
    s.stage=fire::Stage::Scorched;
    s.steel=true;
    s.floors=6;
    s.breaches.push_back({{},3,6,1,true});
    CHECK(home.cost(&s)>0);
    CHECK(home.cost(&s)<100'000);
    s.breaches.resize(5,s.breaches.front());
    CHECK(home.cost(&s)==100'000);
    s.breaches.push_back({{},6,9,1,false,true});
    CHECK(home.cost(&s)==100'000);
    for (int i=0;i<fire::kSlabFailureHits;++i) s.breaches.push_back({{},6,9,1,true});
    CHECK(home.cost(&s)==200'000);
    s.stage=fire::Stage::Rubble;
    CHECK(home.cost(&s)==600'000);
}

TEST_CASE("police: road access, nearby development and tree size affect the bill") {
    fire::Trunk tree{{},.3f,7.f,5.f,12.f};
    CHECK(treeCost(tree,2000,4000)==10);
    CHECK(treeCost(tree,10,4000)==100);
    CHECK(treeCost(tree,10,0)==700);
    tree.top=24.f;
    CHECK(treeCost(tree,10,0)==1400);
    CHECK(vehiclePrice(gen::Model::Sedan)>vehiclePrice(gen::Model::CruiserBike));
    CHECK(kRoad==10'000);
}

TEST_CASE("police: saved timers retain their original deadlines without leaking pool IDs") {
    Record r;
    r.offence({4,9},100,100,123,false);
    r.advance(179.);
    r.offence({8,7},1000,1000,0,true);
    auto bytes=saves::encode(r.history());
    History h;
    REQUIRE(saves::decode(bytes,h));
    Record restored;
    restored.restore(h);
    restored.incapacitated(123);
    CHECK(restored.wanted().centre==glm::dvec2(8,7));
    restored.advance(1.);
    CHECK(restored.wanted().centre==glm::dvec2(4,9));
    CHECK(restored.history().active.size()==2);
    bytes.pop_back();
    CHECK_FALSE(saves::decode(bytes,h));
    h.pending.front().filed=0.;
    CHECK_FALSE(saves::decode(saves::encode(h),h));
}

TEST_CASE("police: sight beyond 100 metres and unwitnessed incidents cannot start a chase") {
    Dispatch d;
    Record r;
    r.offence({},1200,1200,0,false);
    d.begin(r);
    CHECK_FALSE(d.observe(r,{},10.,false,true));
    r.advance(kReportingDelay);
    d.begin(r);
    CHECK_FALSE(d.observe(r,{200.,0.},80.,false,true));
    CHECK_FALSE(d.observe(r,{},100.01,false,true));
    CHECK_FALSE(d.observe(r,{},50.,false,false));
    CHECK(d.observe(r,{},100.,false,true));
    CHECK(d.tracking());
    d.begin(r);
    CHECK(d.observe(r,{600.,0.},1000.,true,false));
    CHECK_FALSE(d.observe(r,{600.,0.},75.,false,true));
    d.begin(r);
    CHECK_FALSE(d.observe(r,{600.,0.},1000.1,true,true));
    CHECK_FALSE(d.tracking());
}

TEST_CASE("police: incoming units cannot restart the pursuit timer for the same crime") {
    Record r;
    Dispatch d;
    r.offence({},kScramLimit,kScramLimit,0,true);
    d.begin(r);
    REQUIRE(d.observe(r,{},10.,false,true));
    r.advance(590.);
    d.begin(r);
    CHECK(d.observe(r,{},150.,true,true));
    CHECK(d.observe(r,{},90.,false,true));
    r.advance(10.);
    d.begin(r);
    CHECK_FALSE(d.observe(r,{},10.,true,true));
    CHECK_FALSE(d.observe(r,{},10.,false,true));
    CHECK_FALSE(d.tracking());
    r.advance(1.);
    r.offence({},100,100,0,true);
    d.begin(r);
    CHECK(d.observe(r,{},80.,false,true));
    r.subdued();
    d.begin(r);
    CHECK_FALSE(d.observe(r,{},1.,true,true));
    CHECK(groundLimit(1)==1);
    CHECK(groundLimit(2)==3);
    CHECK(airLimit(1)==0);
    CHECK(airLimit(2)==1);
    CHECK(airLimit(3)==2);
    CHECK(assign(42,3,0,false)==Unit::Van);
    CHECK(sector(42,{.01,.01})==sector(42,{9999.,9999.}));
    CHECK(sector(42,{-.01,.01})!=sector(42,{.01,.01}));
}

TEST_CASE("police: smoke is investigated once per fire after several minutes, sometimes in the wild") {
    SmokeWatch w;
    w.notice(42,{100,100},0.,false);
    w.notice(42,{102,102},30.,false);
    CHECK_FALSE(w.next({},149.));
    CHECK_FALSE(w.next({900,900},240.));
    auto call=w.next({},240.);
    REQUIRE(call);
    CHECK(call->site==glm::dvec2(100,100));
    CHECK_FALSE(w.next({},300.));
    w.notice(42,{120,120},301.,false);
    CHECK_FALSE(w.next({},542.));
    int sparse=0;
    for (unsigned i=0;i<100;++i) {
        SmokeWatch rural;
        rural.notice(i,{400,500},0.,true);
        rural.notice(i,{400,501},150.,true);
        if (rural.next({400,500},240.)) ++sparse;
    }
    CHECK(sparse>0);
    CHECK(sparse<50);
}

TEST_CASE("police: craters count newly ignited, stripped and uprooted trees once") {
    fire::Scene forest;
    const grid::CellCoord cell{7,6};
    std::vector<fire::Trunk> trees;
    for (const float x:{0,3,14,22,30}) trees.push_back({{45+x,0,45},.5f,5.f,4.f,12.f});
    forest.load(cell,trees);
    forest.light({cell,trees.front()});
    const fire::Scorch mark{{45,0,45},{},20,true,true};
    std::vector<fire::Tree> changed;
    CHECK(forest.scorch(cell,mark,true,&changed));
    REQUIRE(changed.size()==3);
    CHECK(changed[0].trunk.base==trees[1].base);
    CHECK(changed[1].trunk.base==trees[2].base);
    CHECK(changed[2].trunk.base==trees[3].base);
    CHECK_FALSE(forest.scorch(cell,mark,true,&changed));
    CHECK(changed.size()==3);
}

TEST_CASE("police: vehicle repair is capped per body even if a puncture precedes a fire") {
    Repairs repairs;
    const auto price=vehiclePrice(gen::Model::Sedan);
    CHECK(repairs.add(1,180,price)==180);
    CHECK(repairs.add(1,price,price)==price-180);
    CHECK(repairs.add(1,100,price)==0);
    CHECK(repairs.add(2,price,price)==price);
    CHECK(aircraftPrice(gen::Craft::Widebody)>=kScramLimit);
    CHECK(aircraftPrice(gen::Craft::Fighter)>kSmallLimit);
}

TEST_CASE("police: dispatch and automatic replacement apply to individual rooftop aircraft") {
    Hangar hangar;
    constexpr Pad first{76,0},second{76,1};
    CHECK(hangar.available(first,0.));
    hangar.deploy(first,true);
    CHECK_FALSE(hangar.available(first,5.));
    CHECK(hangar.available(second,5.));
    const auto price=aircraftPrice(gen::Craft::PoliceHeli);
    CHECK(hangar.damage(first,750,7.)==750);
    CHECK(hangar.damage(first,price,10.)==price-750);
    CHECK(hangar.damage(first,price,11.)==0);
    CHECK_FALSE(hangar.available(first,10.+kExpiry-.1));
    CHECK(hangar.available(first,10.+kExpiry));
    CHECK(hangar.available(second,10.+kExpiry));
}

TEST_CASE("police: saving between impacts keeps the assessment, smoke call and damaged roof pad") {
    Duty before;
    before.record.advance(100.);
    before.record.offence({42,18},30'000,30'000,0,true);
    before.claims.restore({{{1,2},99,{42,10,18},{{8,10},1.},30'000,true,1}});
    before.smoke.notice(44,{42,18},100.,false);
    const auto price=aircraftPrice(gen::Craft::PoliceHeli);
    CHECK(before.hangar.damage({123,1},price/2,100.)==price/2);
    before.hangar.deploy({123,1},true);
    before.hangar.deploy({123,0},true);
    before.dispatch.restore(90.);
    Checkpoint saved;
    REQUIRE(saves::decode(saves::encode(before.snapshot()),saved));
    Duty after;
    after.restore(std::move(saved),{});
    CHECK(after.dispatch.closed()==90.);
    CHECK(after.hangar.available({123,0},100.));
    CHECK(after.hangar.available({123,1},100.));
    CHECK(after.hangar.damage({123,1},price,101.)==price/2);
    CHECK_FALSE(after.hangar.available({123,1},102.));
    CHECK_FALSE(after.smoke.next({42,18},242.));
    CHECK(after.smoke.next({42,18},341.).has_value());
    REQUIRE(after.claims.pending().size()==1);
    auto c=after.claims.pending()[0];
    CHECK(c.region==1);
    CHECK(c.automatic);
    fire::Structure rubble;
    rubble.stage=fire::Stage::Rubble;
    CHECK(c.increase(&rubble)==70'000);
    CHECK(c.increase(&rubble)==0);
    after.standDown();
    CHECK(after.claims.pending().empty());
    CHECK(after.record.history().total==30'000);
    auto old=saves::encode(before.record.history());
    REQUIRE(saves::decode(old,saved));
    CHECK(saved.costs.empty());
    CHECK(saved.closed==-1.);
    CHECK(saves::encode(saved)==old);
    auto invalid=before.snapshot();
    invalid.maintenance.front().pad.index=2;
    CHECK_FALSE(saves::decode(saves::encode(invalid),saved));
    auto partial=saves::encode(before.snapshot());
    partial.pop_back();
    CHECK_FALSE(saves::decode(partial,saved));
}

TEST_CASE("police: losing the quarry and reloading cannot reset the search deadline") {
    Duty duty;
    auto& d=duty.dispatch;
    auto& r=duty.record;
    r.advance(32.);
    r.offence({},kScramLimit,kScramLimit,0,true);
    d.begin(r);
    REQUIRE(d.observe(r,{},10.,false,true));
    r.advance(250.);
    d.begin(r);
    REQUIRE_FALSE(d.observe(r,{},1010.,true,true));
    CHECK_FALSE(d.tracking());
    Checkpoint save;
    REQUIRE(saves::decode(saves::encode(duty.snapshot()),save));
    CHECK(save.began==32.);
    duty.restore(std::move(save),{});
    r.advance(349.);
    d.begin(r);
    CHECK_FALSE(d.tracking());
    CHECK(d.observe(r,{},50.,false,true));
    r.advance(1.);
    d.begin(r);
    CHECK_FALSE(d.observe(r,{},40.,true,true));
    CHECK_FALSE(d.searching(r,{}));
    CHECK(d.closed()==632.);
    r.advance(2.);
    r.offence({},100,100,0,true);
    d.begin(r);
    CHECK(d.observe(r,{},15.,false,true));
    CHECK(d.began()==634.);
    auto bad=duty.snapshot();
    bad.began+=10.;
    CHECK_FALSE(saves::decode(saves::encode(bad),save));
}

TEST_CASE("police: travel across outer chart seams keeps active and delayed reports and smoke nearby") {
    const auto planet=town::planet(42);
    for (glm::dvec2 direction: {glm::dvec2(-1,0),glm::dvec2(0,-1),glm::dvec2(-1,-1)}) {
        const auto start=direction*(town::kChartSpan*.5-20.);
        const auto landing=town::locate(planet.front(),start+direction*40.);
        const auto& chart=planet[landing.region];
        const auto there=chart.toWorld(landing.local);
        Duty duty;
        duty.record.offence(start,100,100,0,true);
        duty.record.offence(start,200,200,7,false);
        duty.smoke.notice(42,start,0.,false);
        REQUIRE_FALSE(duty.dispatch.searching(duty.record,there));
        const auto save=duty.snapshot();
        duty.restore(save,chart);
        CHECK(duty.dispatch.searching(duty.record,there));
        CHECK_FALSE(duty.dispatch.searching(duty.record,there+direction*200.));
        duty.record.advance(181.);
        CHECK(duty.record.history().pending.empty());
        CHECK(duty.dispatch.searching(duty.record,there));
        auto report=duty.smoke.next(there,241.);
        REQUIRE(report);
        CHECK(chart.toLocal(report->site)==landing.local-direction*40.);
        duty.restore(duty.snapshot(),planet.front());
        CHECK(duty.dispatch.searching(duty.record,start));
        CHECK(duty.record.wanted().centre==start);
        duty.restore(save,{});
        CHECK_FALSE(duty.dispatch.searching(duty.record,there));
    }
}
