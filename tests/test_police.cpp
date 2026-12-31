#include "police/record.hpp"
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
    r.offence({22,13},kSwatLimit,kSwatLimit,0,true);
    CHECK(r.wanted().level==3);
    CHECK(r.history().spawn==kSwatLimit+kSmallLimit+9000);
    r.advance(1199.);
    CHECK(r.wanted().level==1);
    r.offence({},0,50,0,false);
    r.subdued();
    CHECK(r.wanted().level==0);
    CHECK(r.history().spawn==0);
    r.advance(1200.);
    CHECK(r.history().total==kSwatLimit+kSmallLimit+9000);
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
    CHECK(severity(kSwatLimit-1)==2);
    CHECK(severity(kSwatLimit)==3);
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
