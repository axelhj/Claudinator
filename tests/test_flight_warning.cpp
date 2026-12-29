#include "audio/flight_warning.hpp"
#include "audio/jet_mix.hpp"
#include "gen/aircraft.hpp"
#include <doctest.h>
#include <vector>

namespace {
using audio::Alert;
constexpr auto flat=[](glm::dvec2) { return 0.; };
float level(const std::vector<float>& audio,int start,int length) {
    double sum=0;
    for (int i=start;i<start+length;++i) sum+=audio.at(i)*audio.at(i);
    return float(std::sqrt(sum/length));
}
}

TEST_CASE("propeller planes have no headset alarms") {
    using gen::Craft;
    CHECK(gen::propPlane(Craft::Cessna));
    CHECK(gen::propPlane(Craft::Ultralight));
    for (auto craft : {Craft::Jet, Craft::Fighter, Craft::Heli, Craft::AttackHeli})
        CHECK_FALSE(gen::propPlane(craft));
}

TEST_CASE("wing stall, sink and projected hillside use distinct priority levels") {
    audio::FlightState s;
    s.position.y=200.;
    s.velocity=s.local={0,0,85};
    s.takeoff=75;
    CHECK(audio::flightAlert(s,flat)==Alert::Clear);
    s.local={0,-27,80};
    CHECK(audio::flightAlert(s,flat)==Alert::Stall);
    s.velocity=s.local={0,0,44};
    CHECK(audio::flightAlert(s,flat)==Alert::Stall);
    s.velocity={0,-20,130};
    s.local={0,0,131};
    CHECK(audio::flightAlert(s,flat)==Alert::Sink);
    s.position.y=48;
    CHECK(audio::flightAlert(s,flat)==Alert::Terrain);
    s.velocity=s.local={0,0,94};
    s.gearDown=true;
    const auto hill=[](glm::dvec2 p){return p.y>180. ? 54. : 0.;};
    CHECK(audio::flightAlert(s,hill)==Alert::Terrain);
    s.velocity={0,0,-94};
    CHECK(audio::flightAlert(s,hill)==Alert::Clear);
    s.velocity={0,-3,75};
    s.position.y=6;
    CHECK(audio::flightAlert(s,flat)==Alert::Clear);
    s.gearDown=false;
    CHECK(audio::flightAlert(s,flat)==Alert::Terrain);
    s.onGround=true;
    CHECK(audio::flightAlert(s,flat)==Alert::Clear);
}

TEST_CASE("rotor warning permits hovering and safe touchdown but reacts to loss of lift") {
    audio::FlightState s;
    s.helicopter=s.gearDown=true;
    s.position.y=110;
    CHECK(audio::flightAlert(s,flat)==Alert::Clear);
    s.rotor=.68f;
    CHECK(audio::flightAlert(s,flat)==Alert::Stall);
    s.rotor=1.f;
    s.velocity.y=-11;
    CHECK(audio::flightAlert(s,flat)==Alert::Sink);
    s.upright=.15f;
    CHECK(audio::flightAlert(s,flat)==Alert::Stall);
    s.position.y=14.;
    CHECK(audio::flightAlert(s,flat)==Alert::Terrain);
    s.upright=1;
    s.position.y=3.;
    s.velocity.y=-2;
    CHECK(audio::flightAlert(s,flat)==Alert::Clear);
}

TEST_CASE("cockpit alert patterns have distinct pulse counts and fade to silence") {
    for (auto mode:{Alert::Stall,Alert::Sink,Alert::Terrain}) {
        audio::FlightWarning source;
        std::vector<float> samples(audio::kRate);
        source.set(mode);
        for (int i=0;i<10;++i) {
            source.set(mode);
            source.render(samples.data()+i*4800,4800);
        }
        int pulses=0;
        bool sounding=false;
        for (int i=0;i<100;++i) {
            bool active=level(samples,i*480,480)>.04f;
            if (active && !sounding) ++pulses;
            sounding=active;
        }
        CHECK(pulses==(mode==Alert::Terrain ? 5 : mode==Alert::Stall ? 4 : 1));
        source.set(Alert::Clear);
        source.render(samples.data(),4800);
        CHECK(level(samples,2400,2400)<.0001f);
    }
}

TEST_CASE("cockpit boost adds only the local fighter inlet at speed") {
    const auto sample=[](bool inCabin,bool fighter) {
        audio::Mixer mixer;
        audio::JetMix jet;
        jet.start(mixer,42,glm::dvec3(0),fighter);
        jet.follow(mixer,glm::dvec3(0),1.f,960.f,inCabin);
        std::vector<float> samples(2*audio::kRate);
        mixer.render(samples.data(),audio::kRate);
        return samples;
    };
    auto pilot=sample(true,true);
    const auto outside=sample(false,true);
    for (std::size_t i=0;i<pilot.size();++i) pilot[i]-=outside[i];
    const auto added=level(pilot,48000,48000),base=level(outside,48000,48000);
    CHECK(added>.007f);
    CHECK(added<base*.3f);
    MESSAGE("Inlet boost at 960 km/h RMS "<<added<<", original mix RMS "<<base);
    CHECK(sample(false,false)==sample(true,false));
}

TEST_CASE("headset cuts through the limited world mix and releases between beeps") {
    struct Loud final : audio::Source {
        void render(float* out,int n) override { std::fill_n(out,n,4.f); }
    };
    audio::Mixer mixer;
    // Drive only the right channel into saturation. The left should still
    // reproduce the exact same centered beep as a headset on its own.
    mixer.setListener({{38000,1200,-40},{0,0,-1}});
    mixer.play(std::make_unique<Loud>(),glm::dvec3(38000,1200,-41));
    const auto id=mixer.playHeadset(std::make_unique<audio::FlightWarning>());
    auto& warning=static_cast<audio::FlightWarning&>(*mixer.source(id));
    audio::FlightWarning reference;
    reference.set(Alert::Sink);
    warning.set(Alert::Sink);
    std::vector<float> signal(audio::kRate),mix(2*audio::kRate);
    reference.render(signal.data(),audio::kRate);
    // Exercise mixer state across many audio callbacks.
    for (int i=0;i<audio::kRate;i+=480) mixer.render(mix.data()+2*i,480);
    float peak=0,error=0,world=0;
    for (int i=0;i<audio::kRate;++i) {
        peak=std::max({peak,std::abs(mix[2*i]),std::abs(mix[2*i+1])});
        error=std::max(error,std::abs(mix[2*i]-signal[i]));
        if (i>=1200 && i<6000) world=std::max(world,mix[2*i+1]-signal[i]);
    }
    CHECK(peak<=1.f);
    CHECK(error<.00001f);
    CHECK(level(signal,1200,4800)>.2f);
    CHECK(world>.42f);
    CHECK(world<.48f);
    CHECK(mix.back()==1.f);
    warning.set(Alert::Clear);
    mixer.render(mix.data(),480);
    CHECK_FALSE(mixer.playing(id));
    CHECK(mix[959]==1.f);
    MESSAGE("Headset peak background gain ",world,", centered tone RMS ",level(signal,1200,4800));
}
