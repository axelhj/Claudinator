#pragma once

#include "audio/distant_blast.hpp"
#include "replay_motion.hpp"

#include <algorithm>
#include <memory>
#include <optional>
#include <span>
#include <vector>

namespace replay {

enum class Kind { Shot, Blast, Bomb, Flame, Knock, Step, Hatch };

struct Sound {
    double time;
    glm::dvec3 at;
    Kind kind = Kind::Shot;
    float pitch = 1.f;
};

class Audio {
    struct Track {
        audio::Mixer mixer;
        EngineTrack motion;
        audio::BlastArrivals arrivals;
        std::vector<blast::Event> blasts;
        std::size_t next = 0;
        double time = 0.;
        bool paused = false;

        void start(std::span<const Sound> events,double now) {
            constexpr audio::BlastProfile profile{};
            constexpr double reach=std::max(profile.bombReach,profile.shellReach);
            time=now-reach/profile.soundSpeed;
            const auto first=std::lower_bound(events.begin(),events.end(),time,
                [](const Sound& event,double t){ return event.time<t; });
            next=std::size_t(first-events.begin());
            advance(events,now,true);
        }

        void advance(std::span<const Sound> events,double now,bool starting=false) {
            const auto ear=mixer.listener().pos;
            constexpr audio::BlastProfile profile{};
            while (next<events.size() && events[next].time<=now) {
                const auto& event=events[next++];
                const auto key=rng::hash(0x501D,next);
                if (event.kind==Kind::Blast || event.kind==Kind::Bomb) {
                    const bool heavy=event.kind==Kind::Bomb;
                    if (starting && event.time<now) {
                        const double radius=(now-event.time)*profile.soundSpeed;
                        if (radius>=profile.reach(heavy) ||
                            radius>glm::distance(ear,event.at+glm::dvec3(0,1,0))) continue;
                    }
                    if (time<event.time && !blasts.empty()) arrivals.update(mixer,blasts,event.time-time);
                    time=event.time;
                    blasts.push_back({event.at,heavy});
                    arrivals.update(mixer,blasts,0.);
                    continue;
                }
                if ((starting && event.time<now) || mixer.voices()>=24) continue;
                const double distance=glm::distance(ear,event.at);
                if (event.kind==Kind::Hatch && distance<100.)
                    mixer.play(std::make_unique<audio::BombHatch>(key),event.at,
                               audio::BombHatch::kPlaybackGain,100.f,18.f);
                else if (event.kind==Kind::Shot && distance<600.)
                    mixer.play(std::make_unique<audio::Gunshot>(key,event.pitch),event.at,1.f,600.f);
                else if (event.kind==Kind::Flame && distance<85.)
                    mixer.play(std::make_unique<audio::FlameJet>(key),event.at,.8f,85.f);
                else if (event.kind==Kind::Step && distance<40.)
                    mixer.play(std::make_unique<audio::Step>(key,event.pitch),event.at,.8f,40.f);
                else if (event.kind==Kind::Knock && distance<12.)
                    mixer.play(std::make_unique<audio::Knock>(key),event.at,.5f,12.f);
            }
            if (now>time && !blasts.empty()) arrivals.update(mixer,blasts,now-time);
            time=now;
        }
    };
    std::optional<Track> track_;

public:
    bool active() const { return track_.has_value(); }
    std::size_t voices() const { return track_ ? track_->mixer.voices() : 0; }

    // The sound log is chronological and stable throughout playback.
    // Return true when queued samples belong to the previous transport state.
    bool update(std::span<const Sound> events,double time,audio::Listener listener,bool paused=false,
                const Motion& motion={}) {
        const bool seek=!track_ || time<track_->time || time-track_->time>.5 ||
            (paused && time!=track_->time) || track_->next>events.size();
        if (seek) track_.emplace();
        auto& track=*track_;
        const bool changed=seek || paused!=track.paused;
        track.paused=paused;
        track.mixer.setListener(listener);
        track.motion.update(track.mixer,motion);
        if (seek) track.start(events,time);
        else if (!paused) track.advance(events,time);
        return changed;
    }

    void live() { track_.reset(); }

    void render(audio::Mixer& live,float* stereo,int frames) {
        if (!track_) live.render(stereo,frames);
        else if (track_->paused) std::fill_n(stereo,2*frames,0.f);
        else track_->mixer.render(stereo,frames);
    }
};

}
