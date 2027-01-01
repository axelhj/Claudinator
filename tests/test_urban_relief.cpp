#include "shared_plan.hpp"
#include "city_contours.hpp"
#include "city_mix.hpp"
#include "plan.hpp"
#include "start_region.hpp"
#include "climate_surveys.hpp"
#include "layout.hpp"
#include <doctest.h>
#include <algorithm>

namespace urban_test {
using Point=glm::dvec2;

struct Sample {
    std::vector<double> levels,slopes;
    void probe(const town::Plan& plan,Point p) {
        const auto& land=plan.island();
        const auto tile=plan.metro().tile(town::layoutAt(p));
        if (!tile || land.shore(p)<200. || plan.waterReserved(p,24.) || plan.onAirfield(p,80.)) return;
        const double h=land.ground(p);
        if (h<=0.) return;
        const auto rise=[&](Point d){return (land.ground(p+d)-land.ground(p-d))/80.;};
        slopes.push_back(glm::length(Point(rise({40.,0.}),rise({0.,40.}))));
        levels.push_back(h);
    }

    void report(std::uint64_t seed,unsigned id,double radius) {
        if (slopes.empty()) return;
        std::sort(slopes.begin(),slopes.end());
        std::sort(levels.begin(),levels.end());
        const auto n=levels.size();
        MESSAGE("City ",seed,"/",id," radius ",radius," m across ",n," developed samples, relief p05–95 ",
                levels[n*95/100]-levels[n*5/100]," m, slope p50 ",slopes[n/2]*100.,
                "% p90 ",slopes[n*9/10]*100.,"% p99 ",slopes[n*99/100]*100.,"%");
    }
};

inline Sample city(const town::Plan& plan,double radius) {
    Sample sample;
    const auto mid=plan.startCentre();
    for (double z=-radius;z<=radius;z+=135.) for (double x=-radius;x<=radius;x+=135.) {
        const auto offset=Point(x,z);
        if (glm::length(offset)<=radius) sample.probe(plan,mid+offset);
    }
    sample.report(plan.frame().worldSeed,plan.frame().id,radius);
    return sample;
}
}

TEST_CASE("urban relief: city area scales with population while regional airports stay put") {
    using namespace town;
    using namespace town::province;
    int sizes[3]{},airports=0;
    for (unsigned seed:{42u,7u,197u}) for (const auto& frame:planet(seed)) {
        const auto land=terrainBase(frame);
        auto area=survey(land,startingWindow(frame).province,false);
        auto original=area;
        for (auto& site:original.settlements) {
            if (site.catchment<850000) {
                CHECK(site.population==site.catchment);
                continue;
            }
            const int divisor=site.catchment/site.population;
            REQUIRE((divisor==1 || divisor==2 || divisor==4));
            CHECK(site.population==site.catchment/divisor);
            ++sizes[divisor/2];
            const double scale=CityMix(site.id,site.catchment).scale;
            const double radius=std::min(12800.,std::sqrt(double(site.catchment))*scale);
            const double ratio=site.bypass.radius/radius;
            CHECK(ratio*ratio==doctest::Approx(1./divisor).epsilon(.00001));
            site.population=site.catchment;
        }
        std::vector<Airfield> before,after;
        surveyFields(land,original,before);
        surveyFields(land,area,after);
        REQUIRE(before.size()==after.size());
        for (std::size_t i=0;i<before.size();++i) {
            CHECK(before[i].centre==after[i].centre);
            CHECK(before[i].length==after[i].length);
            CHECK(before[i].along==after[i].along);
            ++airports;
        }
    }
    for (auto count:sizes) CHECK(count>0);
    CHECK(airports>10);
}

TEST_CASE("urban relief: legacy folds, gentle rolls and irregular summits coexist") {
    using namespace town::province;
    int retained=0,gentle=0,hilly=0,tall=0;
    for (unsigned id=1;id<=600;++id) {
        Sketch area{Key{},id,0.,{Settlement{id,{},1200000,{}}},{},{}};
        auto& site=area.settlements.front();
        site.bypass.radius=12800.;
        const terrain::CityContours surface(std::span(&area,1),{});
        // The same relief survey below city size still gets the original folds.
        site.population=site.catchment=45000;
        const terrain::CityContours original(std::span(&area,1),{});
        double sum=0.,baseline=0.,highest=0.;
        bool same=true;
        for (int j=-10;j<=10;++j) for (int i=-10;i<=10;++i) {
            const auto p=Point(i,j)*850.;
            const double h=surface.rise(p,10000.,400.),prior=original.rise(p,10000.,400.);
            same&=h==prior;
            sum+=h*h;
            baseline+=prior*prior;
            highest=std::max(highest,h);
        }
        if (same) ++retained;
        else if (sum<.5*baseline) ++gentle;
        else if (sum>baseline) ++hilly;
        tall+=highest>140.;
    }
    CHECK(retained>170);
    CHECK(retained<230);
    CHECK(gentle>14);
    CHECK(gentle<46);
    CHECK(hilly>335);
    CHECK(tall>120);
    CHECK(tall<hilly);
}

TEST_CASE("urban relief: survey developed ground in the starter city" * doctest::test_suite("full")) {
    const auto frame=town::startRegion(42);
    const town::Plan plan(frame);
    const auto inside=urban_test::city(plan,3600.);
    const auto outside=urban_test::city(plan,10000.);
    REQUIRE(inside.slopes.size()>800);
    REQUIRE(outside.slopes.size()>5000);
    CHECK(inside.slopes[inside.slopes.size()/2]>.015);
    CHECK(inside.slopes[inside.slopes.size()*9/10]<.08);
    CHECK(outside.slopes[outside.slopes.size()/2]>.015);
}

TEST_CASE("urban relief: a formerly level city has rolling streets" * doctest::test_suite("full")) {
    const town::Plan plan(town::startRegion(7));
    const auto sample=urban_test::city(plan,3500.);
    const auto n=sample.levels.size();
    REQUIRE(n>1000);
    CHECK(sample.levels[n*95/100]-sample.levels[n*5/100]>45.);
    CHECK(sample.slopes[n/2]>.015);
    CHECK(sample.slopes[n*99/100]<.1);
}

TEST_CASE("urban relief: everyday streets cross varied ground across the continents" * doctest::test_suite("full")) {
    int varied=0;
    for (unsigned id=0;id<town::kRegionCount;++id) {
        CAPTURE(id);
        const auto frame=town::startRegion(42,id);
        REQUIRE(frame.streaming);
        REQUIRE(frame.id==id);
        const town::Plan plan(frame);
        const auto sample=urban_test::city(plan,3500.);
        REQUIRE(sample.slopes.size()>350);
        // A whole valley can meet an elevation target while the streets
        // themselves sit on one broad plateau. Check built streets too.
        const auto centre=town::layoutAt(plan.startCentre());
        double metres=0.,climbing=0.,steep=0.;
        for (int j=-1;j<=1;++j) for (int i=-1;i<=1;++i) {
            const auto tile=plan.layout(centre+glm::ivec2(i,j));
            if (!tile) continue;
            for (const auto& road:tile->streets.roads) {
                if (road.layer || road.grade || road.hood<=0 || road.sidewalk<=0.) continue;
                for (std::size_t k=1;k<road.pts.size();++k) {
                    const auto a=road.pts[k-1],b=road.pts[k];
                    const double length=glm::distance(a,b);
                    if (length<15.) continue;
                    const double grade=std::abs(plan.island().ground(b)-plan.island().ground(a))/length;
                    metres+=length;
                    if (grade>.01) climbing+=length;
                    if (grade>.14) steep+=length;
                }
            }
        }
        REQUIRE(metres>5000.);
        MESSAGE("City streets ",id," surveyed ",metres," m, above 1% ",climbing/metres,", above 14% ",steep/metres);
        varied+=climbing>.2*metres && sample.slopes[sample.slopes.size()/2]>.007;
        CHECK(steep<.05*metres);
    }
    // A single centre can occupy a plain. A return to uniformly flat
    // settlements should still fail this sample of nine launch cities.
    CHECK(varied>=6);
}

TEST_CASE("urban relief: sample settlements on other continents" * doctest::test_suite("benchmark")) {
    for (const auto seed:{7u,197u}) for (const auto id:{0u,1u,3u,7u,8u}) {
        const auto frame=town::startRegion(seed,id);
        const town::Plan plan(frame);
        const auto sample=urban_test::city(plan,3500.);
        REQUIRE_FALSE(sample.slopes.empty());
        CHECK(sample.slopes[sample.slopes.size()/2]<.12);
    }
}

TEST_CASE("urban relief: settlement contours keep runway plates and tile edges unchanged") {
    using namespace town::province;
    int cities=0,airports=0;
    for (unsigned chart:{0u,1u,7u,8u}) {
        const auto frame=startingWindow(town::planet(42)[chart]);
        const auto land=terrainBase(frame);
        std::vector<town::Airfield> fields;
        const auto areas=windowSurvey(land,frame,fields);
        const terrain::CityContours surface(areas,fields);
        const auto sample=[&](Point p){return surface.rise(p,land.shore(p),land.ground(p));};
        for (const auto& area:areas) {
            const terrain::CityContours single(std::span(&area,1),fields);
            for (const auto& place:area.settlements) if (place.population>=60000) {
                ++cities;
                double maxSlope=0.,low=1.e6,high=-1.e6;
                for (int j=-16;j<=16;++j) for (int i=-16;i<=16;++i) {
                    const auto p=place.centre+Point(i,j)*146.;
                    if (land.shore(p)<500.) continue;
                    const double h=sample(p);
                    if (i%4==0 && j%4==0) CHECK(h==single.rise(p,land.shore(p),land.ground(p)));
                    low=std::min(low,h);
                    high=std::max(high,h);
                    const auto gradient=[&](Point d){return (sample(p+d)-sample(p-d))/20.;};
                    const double slope=glm::length(Point(gradient({0.,10.}),gradient({10.,0.})));
                    maxSlope=std::max(maxSlope,slope);
                }
                CAPTURE(chart);
                CAPTURE(place.id);
                CHECK(maxSlope<.12);
                CHECK(high-low>8.);
            }
            for (int j=-7;j<=7;++j) for (auto k:{-8,8}) {
                CHECK(sample(centre(area.key)+Point(j,k)*span/16.)==0.);
                CHECK(sample(centre(area.key)+Point(k,j)*span/16.)==0.);
            }
        }
        for (const auto& field:fields) {
            ++airports;
            const auto check=[&](const terrain::Pad& pad) {
                for (int i=-5;i<=5;++i) for (int j=-2;j<=2;++j) {
                    const auto side=Point(-pad.axis.y,pad.axis.x);
                    const auto p=pad.centre+pad.axis*(pad.half.x*i*.2)+side*(pad.half.y*j*.5);
                    CHECK(sample(p)==0.);
                }
            };
            check(field.pad());
            if (field.widebodyAirport()) check(field.crossPad());
        }
    }
    CHECK(cities>=4);
    CHECK(airports>10);
}


TEST_CASE("urban relief: test fixtures distinguish reference worlds and streamed provinces") {
    const auto reference=town::startRegion(42,0,{},true);
    const auto local=town::startRegion(42);
    const auto wide=town::startRegion(42,0,local.province);
    const auto adjacent=town::startRegion(42,0,local.province+glm::ivec2(1,0));
    CHECK_FALSE(reference.streaming);
    REQUIRE(local.streaming);
    CHECK(local.neighbours!=15);
    CHECK(wide.neighbours==15);
    CHECK(local.province==wide.province);
    CHECK_FALSE(testPlanKey(local)==testPlanKey(wide));
    CHECK_FALSE(testPlanKey(wide)==testPlanKey(adjacent));
    CHECK_FALSE(testPlanKey(reference)==testPlanKey(town::province::window(reference,{})));
}

TEST_CASE("continental plains: no more than five broad plains or two plain cities on any continent") {
    using namespace town;
    using namespace town::province;
    int plains=0,settled=0;
    for (unsigned seed:{42u,7u,197u}) for (const auto& frame:planet(seed)) {
        const auto land=terrainBase(frame);
        const Plains plan(land);
        CAPTURE(seed);
        CAPTURE(frame.id);
        CHECK(plan.all().size()<=5);
        int cities=0;
        for (const auto& basin:plan.all()) {
            auto area=survey(land,basin.key);
            std::vector<Airfield> fields;
            surveyFields(land,area,fields);
            const terrain::CityContours local(std::span(&area,1),fields,&plan);
            const auto delta=glm::abs(basin.at-centre(basin.key));
            CHECK(std::max(delta.x,delta.y)+basin.reach<span*.5);
            CHECK(land.shore(basin.at)>basin.reach);
            int found=0;
            for (const auto& s:area.settlements) {
                if (s.population<12500 || glm::distance(basin.at,s.centre)>=basin.reach+s.bypass.radius) continue;
                CHECK(basin.city==s.id);
                CHECK(basin.weight(s.centre)>.99);
                ++found;
            }
            CHECK(found==int(basin.city.has_value()));
            cities+=found;
            // Keep some local relief on the plain, including through the
            // middle of the city. Preserve the edge of each runway.
            double low=1.e7,high=-1.e7;
            for (int j=-3;j<=3;++j) for (int i=-3;i<=3;++i) {
                const auto p=basin.at+Point(i,j)*1150.;
                if (basin.weight(p)<.999) continue;
                bool airport=false;
                for (const auto& f:fields) airport|=glm::distance(f.centre,p)<f.length+6300.;
                if (airport) continue;
                const double base=land.ground(p);
                const double h=base+local.rise(p,land.shore(p),base);
                CHECK(std::abs(h-basin.height)<10.);
                low=std::min(low,h);
                high=std::max(high,h);
            }
            if (low<high) CHECK(high-low<18.);
            ++plains;
        }
        MESSAGE("Plains ",seed,"/",frame.id," land ",plan.all().size()," cities ",cities);
        CHECK(cities<=2);
        settled+=cities;
    }
    CHECK(plains>=27);
    CHECK(settled>0);
}

TEST_CASE("continental plains: reserved city stays low through the normal detailed survey"
          * doctest::test_suite("full")) {
    using namespace town;
    const auto frame=planet(42)[0];
    const auto land=province::terrainBase(frame);
    const province::Plains plains(land);
    const auto city=std::find_if(plains.all().begin(),plains.all().end(),[](const auto& p){return bool(p.city);});
    REQUIRE(city!=plains.all().end());
    const Plan plan(province::around(frame,city->at));
    const auto nearby=std::count_if(plan.towns().begin(),plan.towns().end(),[&](const auto& town) {
        return town.city && city->weight(town.centre)>.99;
    });
    CHECK(nearby==1);
    MESSAGE("Seed 42 plain city province ",city->key.x," ",city->key.y);
    urban_test::Sample sample;
    for (int j=-16;j<=16;++j) for (int i=-16;i<=16;++i)
        sample.probe(plan,city->at+glm::dvec2(i,j)*146.);
    sample.report(42,0,2336.);
    REQUIRE(sample.slopes.size()>350);
    CHECK(sample.slopes[sample.slopes.size()/2]<.005);
    CHECK(sample.levels[sample.levels.size()*95/100]-sample.levels[sample.levels.size()/20]<18.);
}
