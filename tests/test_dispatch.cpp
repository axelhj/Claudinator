#include "play.hpp"
#include "campaign.hpp"
#include "save_game.hpp"
#include "save_fixture.hpp"
#include "stream_fixture.hpp"

#include <doctest.h>
#include <array>

namespace {
const People* population() {
    static const People pool(42);
    return &pool;
}
}

TEST_CASE("police: an existing report deploys a real roof helicopter and the crew returns it" * doctest::test_suite("full")) {
    const auto& plan=plan42();
    const auto& list=plan.precincts();
    auto site=std::find_if(list.begin(),list.end(),[](const auto& s) { return s.headquarters; });
    REQUIRE(site!=list.end());
    const auto home=site->pad(0);
    const auto at=glm::dvec2(home.x,home.z)+site->front*3.4;
    save_test::Folder folder;
    saves::Snapshot snapshot;
    snapshot.record.clock=890.;
    snapshot.record.active.push_back({plan.frame().toWorld(at),0.,2*police::kSmallLimit,0});
    REQUIRE(saves::write(saves::location(folder.path,plan),snapshot,true));
    Play p(plan,population());
    battle::Campaign campaign(plan,{});
    WorldSave save(folder.path,plan,p,campaign);
    REQUIRE(save.loaded());
    REQUIRE(p.policeRecord().wanted().level==2);
    p.setTrafficDensity(0);
    Camera camera;
    p.spawn(at,0.f);
    auto step=[&] { p.update({},{},1.f/60.f,camera); };
    stream_test::until([&] { step(); return p.pursuitSounds()[1].gain>0.f; });
    REQUIRE_FALSE(p.patrolParked(*site,0));
    REQUIRE(p.patrolParked(*site,1));
    double maxLift=0.;
    const auto first=p.pursuitSounds()[1];
    REQUIRE(first.gain>0.f);
    CHECK(glm::distance(home,first.at)<.05);
    for (int tick=0;tick<3000 && !p.patrolParked(*site,0);++tick) {
        step();
        const auto heli=p.pursuitSounds()[1];
        if (heli.gain>0.f) maxLift=std::max(maxLift,heli.at.y-home.y);
        if (tick%60) continue;
        std::vector<AircraftDraw> planes;
        p.planes(planes);
        CHECK(std::count_if(planes.begin(),planes.end(),[&](const auto& d) {
            return d.craft==gen::Craft::PoliceHeli && glm::distance(d.origin,home)<160.;
        })==2);
    }
    CAPTURE(maxLift);
    CHECK(maxLift>20.);
    CHECK(maxLift<100.);
    CHECK(p.policeRecord().wanted().level==1);
    CHECK(p.patrolParked(*site,0));
    CHECK(p.patrolParked(*site,1));
    CHECK(p.pursuitSounds()[1].gain==0.f);
}


namespace {
struct Response {
    double start=0.,nearest=500.,firstDistance=0.,arrived=0.,exit=0.,walk=500.;
};

Response investigate(const town::Plan& plan,const town::Precinct& site,double along,float traffic=0) {
    const auto mouth=site.garage();
    const auto entry=glm::dvec2(mouth.x,mouth.z);
    const auto at=entry+site.front*3.2-site.right()*4.;
    const auto incident=entry+site.front*9.+site.right()*along;
    save_test::Folder folder;
    saves::Snapshot snapshot;
    snapshot.record.clock=182.;
    snapshot.record.smoke.push_back({{plan.frame().toWorld(incident),184.},10.,false});
    REQUIRE(saves::write(saves::location(folder.path,plan),snapshot,true));
    Play p(plan,population());
    battle::Campaign campaign(plan,{});
    WorldSave save(folder.path,plan,p,campaign);
    REQUIRE(save.loaded());
    p.setTrafficDensity(traffic);
    Camera camera;
    p.spawn(at,0.f);
    auto step=[&] { p.update({},{},1.f/60.f,camera); };
    stream_test::until([&] { step(); return p.spawned(); });
    CHECK(p.pursuitSounds()[0].gain==0.f);
    Response result;
    for (int i=0;i<60*75 && (!result.exit || result.walk>=12.);++i) {
        step();
        const auto call=p.pursuitSounds()[0];
        if (call.gain<=0.f) continue;
        const double clock=p.policeRecord().history().clock;
        if (result.start==0.) {
            result.start=clock;
            result.firstDistance=glm::distance(call.at,mouth);
        }
        result.nearest=std::min(result.nearest,glm::distance(glm::dvec2(call.at.x,call.at.z),incident));
        if (result.nearest<18. && !result.arrived) result.arrived=clock-184.;
        if (call.gain<.5f && !result.exit) result.exit=clock-184.;
        if (result.exit && i%30==0) {
            std::vector<int> looks;
            std::vector<glm::dvec3> feet;
            std::vector<glm::mat4> joints;
            p.walkers(looks,feet,joints);
            for (std::size_t j=0;j<feet.size();++j) if (looks[j]>=People::kOfficer) {
                const auto xz=glm::dvec2(feet[j].x,feet[j].z);
                result.walk=std::min(result.walk,glm::distance(xz,incident));
            }
        }

    }
    CHECK_FALSE(p.pursued());
    CHECK(p.policeBlips().empty());
    CHECK(p.policeRecord().wanted().level==0);
    return result;
}
}

TEST_CASE("police: an unwitnessed fire calls a cruiser without blaming the player" * doctest::test_suite("full")) {
    const auto& plan=plan42();
    const auto& list=plan.precincts();
    auto site=std::find_if(list.begin(),list.end(),[](const auto& s) { return s.underground; });
    REQUIRE(site!=list.end());
    for (double hand:{-1.,1.}) {
        CAPTURE(hand);
        const auto r=investigate(plan,*site,hand*35.);
        CAPTURE(r.start); CAPTURE(r.nearest);
        CHECK(r.start>=184.);
        CHECK(r.start<185.);
        CHECK(r.nearest<18.);
        CHECK(r.exit>0.);
        CHECK(r.walk<18.);
    }
}

TEST_CASE("police: response from neighbourhood offices and central stations" * doctest::test_suite("benchmark")) {
    const auto& plan=plan42();
    std::array<int,4> count{};
    int started=0,arrived=0,exited=0,checked=0,total=0;
    for (const auto& site:plan.precincts()) {
        auto& n=count[2*site.headquarters+site.underground];
        if (n>=3) continue;
        ++n;
        for (double hand:{-1.,1.}) {
            const auto travel=hand*(n==1 ? 35. : n==2 ? 80. : 120.);
            const auto r=investigate(plan,site,travel);
            ++total;
            started+=r.start>0;
            arrived+=r.arrived>0;
            exited+=r.exit>0;
            checked+=r.walk<18.;
            MESSAGE("HQ ",site.headquarters,", basement ",site.underground,", seed ",site.seed,
                    ", aim ",travel,", origin ",r.firstDistance,", gap ",r.nearest,
                    ", arrival ",r.arrived,", exit ",r.exit,", walk ",r.walk);
        }
    }
    MESSAGE("Smoke calls ",total,", assigned ",started,", approached ",arrived,", dismounted ",exited,", inspected ",checked);
    CHECK(total>=16);
    CHECK(started==total);
    CHECK(exited>=total*9/10);
    CHECK(checked>=total*9/10);
}
