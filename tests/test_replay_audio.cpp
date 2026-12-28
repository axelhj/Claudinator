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

TEST_CASE("replay bounds simultaneous reports and drops expired salvos on a seek") {
    replay::Audio route;
    std::vector<Sound> events(1000,Sound{5.,{0,0,1},Kind::Shot});
    events.insert(events.end(),100,Sound{5.,{0,-1,0},Kind::Bomb});
    route.update(events,5.,{});
    CHECK(route.voices()==40);
    route.update(events,20.,{});
    CHECK(route.voices()==0);
}
