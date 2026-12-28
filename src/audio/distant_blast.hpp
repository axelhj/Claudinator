#pragma once

#include "audio/effects.hpp"
#include "audio/mixer.hpp"
#include "detonation.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

namespace audio {

// Distances are world metres and propagation uses game seconds. Keep the
// point-source falloff next to the explosion, then ease it for distant rolls.
struct BlastProfile {
    double soundSpeed = 343.;
    float bombReach = 30000.f, shellReach = 16000.f;
    float bombFalloff = .27f, shellFalloff = .35f;
    float nearLimit = 15.f;
    float reach(bool bomb) const { return bomb ? bombReach : shellReach; }

    float gain(bool bomb, float distance) const {
        const float knee = std::max(Mixer::kNear,nearLimit);
        if (distance <= knee) return Mixer::kNear / std::max(distance,Mixer::kNear);
        const float level = (Mixer::kNear/knee) * std::pow(knee/distance,bomb ? bombFalloff : shellFalloff);
        // Keep the close mix. Beyond 1 km ease the falloff by 1 dB per
        // doubling, up to 4 dB. The mixer still fades to silence at reach.
        const float km = std::clamp(distance * .001f,1.f,16.f);
        return level * std::pow(km,1.f/6.f);
    }
};

// One dry blast and a diffusion line in the same voice. Near listeners keep
// the original transient. In the distance, closely spaced terrain reflections
// return mostly the bass, with longer, stronger reflections for large bombs.
class BlastReport final : public Source {
public:
    BlastReport(std::uint64_t seed, float distance, bool bomb)
        : dry_(seed), wet_(glm::smoothstep(20.f,1000.f,distance)),
          duration_(int((bomb ? 5.2f : 4.3f)*kRate)) {
        if (wet_ == 0.f) return;
        Rng random(rng::hash(seed,0xB001));
        const float scale = bomb ? 1.f : .71f;
        first_ = int(random.uniform(.075f,.132f)*scale*kRate);
        second_ = int(random.uniform(.148f,.244f)*scale*kRate);
        line_.resize(std::size_t(random.uniform(.31f,.46f)*scale*kRate));
        const float hz = (bomb ? 78.f : 98.f) + 360.f / (1.f + distance/950.f);
        filter_ = 1.f-std::exp(-6.2831853f*hz/kRate);
        feedback_ = bomb ? .34f : .22f;
    }

    void pause(bool paused) { paused_ = paused; }
    bool done() const override { return wet_ == 0.f ? dry_.done() : played_ >= duration_; }

    void render(float* out,int n) override {
        if (paused_) {
            std::fill_n(out,n,0.f);
            return;
        }
        dry_.render(out,n);
        if (wet_ == 0.f) return;
        const int length = int(line_.size());
        for (int i = 0; i < n; ++i) {
            const float reflected = .32f*tap(first_) + .21f*tap(second_) + feedback_*line_[cursor_];
            bass_ += filter_ * (out[i]+reflected-bass_);
            roll_ += filter_ * (bass_-roll_);
            line_[cursor_] = roll_;
            if (++cursor_ == length) cursor_ = 0;
            // Keep subsonic build-up out of the feedback tail.
            slow_ += .0026f*(roll_-slow_);
            const float fade = std::clamp(float(duration_-played_++)/(.3f*kRate),0.f,1.f);
            out[i] = glm::mix(out[i],1.28f*(roll_-slow_),wet_)*fade;
        }
    }

private:
    Blast dry_;
    float wet_, filter_=0, feedback_=0, bass_=0, roll_=0, slow_=0;
    int duration_, played_=0, cursor_=0, first_=0, second_=0;
    bool paused_=false;
    std::vector<float> line_;
    float tap(int delay) const {
        const int i = cursor_ - delay;
        return line_[i < 0 ? i + int(line_.size()) : i];
    }
};

// Pending waves have no audio buffers. Each is heard once, when the expanding
// wave reaches the moving listener. The mixer keeps panning its entire tail.
class BlastArrivals {
public:
    explicit BlastArrivals(BlastProfile profile = {}) : profile_(profile) {}

    void reset(Mixer& mixer, std::size_t history, std::uint64_t seed) {
        for (const auto& voice : active_) mixer.stop(voice.id);
        active_.clear();
        waves_.clear();
        next_ = history;
        seed_ = seed;
        advancing_ = true;
    }

    void update(Mixer& mixer,std::span<const blast::Event> timeline,double seconds,bool active = true) {
        if (timeline.size() < next_) reset(mixer,0,seed_);
        std::erase_if(active_,[&](const Playing& v){ return !mixer.playing(v.id); });
        if (advancing_ != active) {
            advancing_ = active;
            for (const auto& v : active_) static_cast<BlastReport*>(mixer.source(v.id))->pause(!active);
        }
        if (!active) return;
        const auto ear = mixer.listener().pos;
        const double advance = std::max(0.,seconds)*profile_.soundSpeed;
        if (!active_.empty()) {
            const float decay = float(std::exp(-seconds));
            for (auto& v : active_) v.gain *= decay;
        }
        for (auto& wave : waves_) wave.radius += advance;
        for (; next_ < timeline.size(); ++next_) {
            const auto& event = timeline[next_];
            waves_.push_back({event.at + glm::dvec3(0,1,0),rng::hash(seed_,next_),event.heavy,0.});
        }
        std::erase_if(waves_,[&](const Wave& wave) {
            const double range = profile_.reach(wave.bomb);
            const double distance = glm::distance(ear,wave.at);
            if (distance > wave.radius) return wave.radius >= range;
            // Teleporting behind an old wave must not play its missed report.
            if (distance < range && wave.radius-distance <= 10. + advance*4.)
                play(mixer,wave,float(distance));
            return true;
        });
    }

private:
    struct Wave { glm::dvec3 at; std::uint64_t key; bool bomb; double radius; };
    struct Playing { int id; float gain; };
    BlastProfile profile_;
    std::size_t next_ = 0;
    std::uint64_t seed_ = 0;
    bool advancing_ = true;
    std::vector<Wave> waves_;
    std::vector<Playing> active_;

    void play(Mixer& mixer,const Wave& wave,float distance) {
        const float reach = profile_.reach(wave.bomb);
        const bool near = distance <= profile_.nearLimit;
        const float gain = near ? 1.f : profile_.gain(wave.bomb,distance);
        const float radius = near ? Mixer::kNear : std::max(Mixer::kNear,distance);
        const float level = gain*distanceGain(distance,reach,radius);
        // Bound DSP work during simultaneous salvos. A nearby blast can always
        // take a slot from a quieter distant report.
        if (active_.size() >= 16) {
            auto quietest = std::min_element(active_.begin(),active_.end(),
                [](const Playing& a,const Playing& b){ return a.gain < b.gain; });
            if (level <= quietest->gain) return;
            mixer.stop(quietest->id);
            active_.erase(quietest);
        }
        auto report = std::make_unique<BlastReport>(wave.key,distance,wave.bomb);
        active_.push_back({mixer.play(std::move(report),wave.at,gain,reach,radius),level});
    }
};

}
