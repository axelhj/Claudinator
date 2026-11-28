// The sound device (SDL3 audio, app side): one float stereo stream at audio::kRate, fed from
// SDL's audio thread by an audio::Mixer; the game steers the mixer under the same lock (with).
// Without a device (none asked for, as in automated runs, or none there) pump() mixes into
// nothing, so the same sounds code runs.
#pragma once

#include "audio/mixer.hpp"

#include <SDL3/SDL_audio.h>

#include <mutex>
#include <vector>

class Speaker {
public:
    explicit Speaker(bool device);
    ~Speaker();
    Speaker(const Speaker&) = delete;
    Speaker& operator=(const Speaker&) = delete;

    bool ok() const { return stream_ != nullptr; }
    // f(mixer) with the audio thread held off.
    template <class F>
    void with(F&& f) {
        const std::lock_guard lock(mutex_);
        f(mixer_);
    }
    void pause(bool paused);  // the whole device (the menu)
    void pump(float dt);      // no device: mix dt seconds into nothing

private:
    static void SDLCALL feed(void* self, SDL_AudioStream* stream, int additional, int total);

    SDL_AudioStream* stream_ = nullptr;
    bool paused_ = false;
    std::mutex mutex_;
    audio::Mixer mixer_;
    std::vector<float> buffer_, sink_;
};
