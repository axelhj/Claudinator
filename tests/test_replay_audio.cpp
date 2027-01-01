#include "replay_audio.hpp"

#include <doctest.h>
#include <array>
#include <cmath>

namespace {
using replay::Kind;
using replay::Sound;

std::vector<float> listen(replay::Audio& route,audio::Mixer& live) {
    std::vector<float> pcm(2048,1.f);
    route.render(live,pcm.data(),int(pcm.size()/2));
    return pcm;
}
double power(const std::vector<float>& pcm,int channel) {
    double sum=0.;
    for (std::size_t i=channel;i<pcm.size();i+=2) sum+=pcm[i]*pcm[i];
    return sum;
}
}

TEST_CASE("replay audio freezes the live mixer and resumes at its original sample") {
    replay::Audio route;
    audio::Mixer live,reference;
    live.play(std::make_unique<audio::Gunshot>(52));
    reference.play(std::make_unique<audio::Gunshot>(52));
    CHECK(listen(route,live)==listen(route,reference));
    const std::array events{Sound{1.,{5,0,0},Kind::Shot,.82f}};
    CHECK(route.update(events,1.,{}));
    CHECK(route.active());
    const auto shot=listen(route,live);
    CHECK(power(shot,1)>.01);
    CHECK(power(shot,0)<1.e-8);
    CHECK(route.update(events,1.,{},true));
    const auto silence=listen(route,live);
    CHECK(power(silence,0)+power(silence,1)==0.);
    CHECK(route.update(events,1.,{}));
    CHECK(route.voices()==1);
    route.live();
    CHECK_FALSE(route.active());
    CHECK(listen(route,live)==listen(route,reference));
}

TEST_CASE("replay listener turns independently and each report plays once") {
    replay::Audio route;
    audio::Mixer live;
    audio::Listener ear{{3500000.,10.,-7500000.},{1,0,0}};
    const auto right=ear.pos+glm::dvec3(3,0,0);
    const std::array events{
        Sound{1.,right,Kind::Knock}, Sound{1.1,right,Kind::Shot},
        Sound{1.1,ear.pos+glm::dvec3(700,0,0),Kind::Shot}, Sound{1.2,right,Kind::Flame}};
    route.update(events,1.05,ear);
    CHECK(route.voices()==0);
    route.update(events,1.1,ear);
    CHECK(route.voices()==1);
    CHECK(power(listen(route,live),1)>.01);
    ear.right.x=-1;
    route.update(events,1.1,ear);
    listen(route,live); // interpolate the previous pan
    const auto left=listen(route,live);
    CHECK(power(left,0)>.01);
    CHECK(power(left,1)<1.e-8);
    route.update(events,1.2,ear);
    CHECK(route.voices()==2);
    route.update(events,1.,ear,true);
    CHECK(route.voices()==1);
    CHECK(power(listen(route,live),0)==0.);
    route.update(events,1.,ear);
    CHECK(power(listen(route,live),0)>.01);
    route.update(events,8.,ear);
    CHECK(route.voices()==0);
}

TEST_CASE("replay delayed reports survive seeks inside a wave and never leak into live arrivals") {
    replay::Audio route;
    audio::Mixer live;
    audio::BlastArrivals arrivals;
    const std::array log{blast::Event{{343,-1,0},true}};
    arrivals.update(live,log,0.);
    arrivals.update(live,log,.7);
    const std::array events{Sound{25.125,{343,-1,0},Kind::Bomb},Sound{25.375,{343,-1,0},Kind::Blast}};
    route.update(events,25.,{});
    route.update(events,25.4,{});
    route.update(events,25.8,{});
    route.update(events,26.124,{});
    CHECK(route.voices()==0);
    route.update(events,26.126,{});
    CHECK(route.voices()==1);
    route.update(events,26.38,{});
    CHECK(route.voices()==2);
    route.update(events,25.9,{},true);
    CHECK(route.voices()==0);
    route.update(events,26.2,{});
    CHECK(route.voices()==1);
    CHECK(power(listen(route,live),1)>.001);
    route.update(events,28.,{});
    CHECK(route.voices()==0);
    route.live();
    CHECK(live.voices()==0);
    arrivals.update(live,log,.29);
    CHECK(live.voices()==0);
    arrivals.update(live,log,.02);
    arrivals.update(live,log,.1);
    CHECK(live.voices()==1);
}

TEST_CASE("replay plays the bomb hatch closure at half gain") {
    replay::Audio route;
    audio::Mixer live,reference;
    const std::array events{Sound{1.,{4,0,0},Kind::Hatch}};
    route.update(events,1.,{});
    reference.play(std::make_unique<audio::BombHatch>(rng::hash(0x501D,1)),events[0].at,.5f,100.f,18.f);

    std::vector<float> actual(audio::kRate),expected(audio::kRate);
    route.render(live,actual.data(),audio::kRate/2);
    reference.render(expected.data(),audio::kRate/2);
    REQUIRE(power(expected,1)>0.);
    CHECK(actual==expected);
}

TEST_CASE("replay plays one hatch closure per release and keeps the later blast separate") {
    replay::Audio route;
    audio::Mixer live;
    const std::array events{Sound{1.,{4,0,0},Kind::Hatch},
                            Sound{1.65,{4,0,0},Kind::Hatch},
                            Sound{2.,{343,-1,0},Kind::Bomb}};
    route.update(events,.95,{});
    REQUIRE(route.voices()==0);
    for (double t:{1.,1.65}) {
        route.update(events,t,{});
        route.update(events,t,{});
        REQUIRE(route.voices()==1);
        std::vector<float> pcm(audio::kRate);
        route.render(live,pcm.data(),int(pcm.size()/2));
        CHECK(power(pcm,0)<1.e-7);
        const auto energy=[&](int from) {
            double e=0.;
            for (int i=from*audio::kRate/1000;i<(from+10)*audio::kRate/1000;++i)
                e+=pcm[2*i+1]*pcm[2*i+1];
            return e;
        };
        CHECK(energy(82)>4.*energy(65));
        CHECK(energy(119)>1.);
        CHECK(energy(375)==0.);
        CHECK(route.voices()==0);
        route.update(events,t+.4,{});
    }
    route.update(events,2.5,{});
    route.update(events,2.99,{});
    CHECK(route.voices()==0);
    route.update(events,3.01,{});
    CHECK(route.voices()==1);
    route.update(events,1.,{{150.,0.,0.}});
    CHECK(route.voices()==0);
}

TEST_CASE("replay bounds simultaneous reports and drops expired salvos on a seek") {
    replay::Audio route;
    std::vector<Sound> events(1000,Sound{5.,{0,0,1},Kind::Shot});
    events.insert(events.end(),100,Sound{5.,{0,-1,0},Kind::Bomb});
    route.update(events,5.,{});
    CHECK(route.voices()==40);
    route.update(events,20.,{});
    CHECK(route.voices()==0);
}

TEST_CASE("replay reconstructs continuous transport sound and releases each source on exit") {
    replay::Audio route;
    audio::Mixer live;
    using Source=replay::Motion::Source;
    double now=0.;
    replay::Motion source;
    source.at={1.,0.,0.};
    source.rpm=1700.f;
    source.load=.73f;
    source.slip=.56f;
    source.speed=22.f;
    for (auto mode:{Source::Car,Source::Motor,Source::Jet,Source::Fighter,Source::Rail,Source::None}) {
        source.source=mode;
        route.update({},now+=.12,{},false,source);
        const auto count=mode==Source::None ? 0u : mode==Source::Fighter ? 3u :
                         mode==Source::Car || mode==Source::Jet ? 2u : 1u;
        CHECK(route.voices()==count);
        const auto pcm=listen(route,live);
        CHECK((power(pcm,1)>0.)==(mode!=Source::None));
        route.update({},now,{},true,source);
        CHECK(power(listen(route,live),1)==0.);
        route.update({},now,{},false,source);
        CHECK(route.voices()==count);
    }
    const std::array steps{Sound{now+.05,{.5,0,0},Kind::Step,.81f}};
    route.update(steps,now+.03,{});
    CHECK(route.voices()==0);
    route.update(steps,now+.06,{});
    CHECK(route.voices()==1);
    CHECK(power(listen(route,live),1)>0.);
}

TEST_CASE("replay keeps engine movement smooth without blending across vehicle switches") {
    using Source=replay::Motion::Source;
    replay::Motion m{Source::Car,{5.,0.,0.},.9f,180.f,1200.f,.2f};
    const replay::Motion later{Source::Car,{7.,0.,0.},.9f,180.f,2200.f,.8f};
    m.interpolate(later,.45f,.1);
    CHECK(m.at.x==doctest::Approx(5.9));
    CHECK(m.rpm==doctest::Approx(1650.));
    CHECK(m.load==doctest::Approx(.47));
    m.interpolate({Source::Rail,{2.,0.,0.}},.5f,.2);
    CHECK(m.at.x==doctest::Approx(5.9));
    CHECK(m.source==Source::Car);
}

TEST_CASE("review: police signals pan independently of the player's vehicle and stop between incidents") {
    replay::Motion a,b;
    a.signals[0]={36,{-16,0,0},.8f,false};
    b.signals[0]={36,{-12,0,0},.4f,false};
    a.interpolate(b,.25f,.2);
    CHECK(a.signals[0].at.x==doctest::Approx(-15.));
    CHECK(a.signals[0].gain==doctest::Approx(.7f));
    b.signals[0].id=93;
    a.interpolate(b,.5f,.2);
    CHECK(a.signals[0].at.x==doctest::Approx(-15.));
    audio::Mixer m;
    replay::EngineTrack track;
    std::array<float,4096> block{};
    auto channels=[&] {
        m.render(block.data(),int(block.size()/2));
        double left=0,right=0;
        for (std::size_t i=0;i<block.size();i+=2) {
            left+=std::abs(block[i]);
            right+=std::abs(block[i+1]);
        }
        return glm::dvec2(left,right);
    };
    track.update(m,a);
    REQUIRE(m.voices()==1);
    auto power=channels();
    CHECK(power.x>10.);
    CHECK(power.y<1.e-3);
    a.signals[1]={55,{55,0,0},.8f,false};
    track.update(m,a);
    CHECK(m.voices()==2);
    CHECK(channels().y>10.);
    a.signals[0]={};
    track.update(m,a);
    CHECK(m.voices()==1);
    power=channels();
    CHECK(power.x<1.e-3);
    CHECK(power.y>10.);
    track.update(m,{});
    CHECK(m.voices()==0);
    CHECK(channels()==glm::dvec2(0.));
}

TEST_CASE("replay restores engine sound when a rider stops pushing backwards") {
    replay::Audio route;
    audio::Mixer live;
    replay::Motion bike{replay::Motion::Source::Car,{1.,0.,0.},0.f,250.f,1100.f};
    route.update({},0.,{},false,bike);
    CHECK(power(listen(route,live),1)==0.);
    bike.gain=.9f;
    route.update({},.15,{},false,bike);
    CHECK(power(listen(route,live),1)>0.);
}
