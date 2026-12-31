#pragma once

#include "audio/jet_mix.hpp"
#include "audio/patrol.hpp"

#include <glm/glm.hpp>
#include <memory>

namespace replay {

// Store the control signals used to synthesize the moving player's
// sounds. Each playback has its own oscillators, phase and listener.
struct Motion {
    enum class Source { None, Car, Motor, Jet, Fighter, Rail };
    Source source=Source::None;
    glm::dvec3 at{};
    float gain=1.f, reach=250.f;
    float rpm=0.f, load=0.f, speed=0.f, slip=0.f;
    audio::Engine::Layout layout=audio::Engine::Layout::Four;
    int gear=0;
    police::Signals signals{};

    void interpolate(const Motion& next,float t,double seconds) {
        police::blend(signals,next.signals,t);
        if (source==Source::None || source!=next.source || glm::distance(at,next.at)>650.*seconds+.25) return;
        at=glm::mix(at,next.at,double(t));
        rpm=glm::mix(rpm,next.rpm,t);
        load=glm::mix(load,next.load,t);
        speed=glm::mix(speed,next.speed,t);
        slip=glm::mix(slip,next.slip,t);
        gain=glm::mix(gain,next.gain,t);
    }
};

class EngineTrack {
    using Source=Motion::Source;
    Source source_=Source::None;
    int voice_=0, tyres_=0;
    audio::JetMix jet_;
    audio::PatrolMix patrol_;
public:
    void update(audio::Mixer& mixer,const Motion& p) {
        patrol_.update(mixer,p.signals);
        if (source_!=p.source) {
            mixer.stop(voice_);
            mixer.stop(tyres_);
            voice_=tyres_=0;
            jet_.stop(mixer);
            source_=p.source;
        }
        if (source_==Source::None) return;
        const auto key=rng::hash(0x501D,int(p.source));
        if (source_==Source::Jet || source_==Source::Fighter) {
            const bool fighter=source_==Source::Fighter;
            if (!jet_.running(mixer,fighter)) jet_.start(mixer,key,p.at,fighter);
            jet_.follow(mixer,p.at,p.load);
            return;
        }
        if (source_==Source::Rail) {
            if (!voice_) voice_=mixer.play(std::make_unique<audio::Rumble>(key),p.at,p.gain,p.reach);
            mixer.move(voice_,p.at);
            static_cast<audio::Rumble*>(mixer.source(voice_))->set(p.speed);
            return;
        }
        if (!voice_) voice_=mixer.play(std::make_unique<audio::Engine>(key),p.at,p.gain,p.reach);
        mixer.move(voice_,p.at);
        mixer.setGain(voice_,p.gain);
        static_cast<audio::Engine*>(mixer.source(voice_))->set(p.rpm,p.load,p.layout,p.gear);
        if (source_==Source::Car) {
            if (!tyres_) tyres_=mixer.play(std::make_unique<audio::Squeal>(rng::hash(key,1)),p.at,p.gain,p.reach);
            mixer.move(tyres_,p.at);
            static_cast<audio::Squeal*>(mixer.source(tyres_))->set(p.slip);
        }
    }
};

}
