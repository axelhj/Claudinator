                                                                                             
                                                                                               
                                                                                           
                                         
#pragma once

#include "audio/mixer.hpp"
#include "replay_audio.hpp"

#include <SDL3/SDL_audio.h>

#include <mutex>
#include <vector>

class Speaker {
public:
    explicit Speaker(bool device);
    ~Speaker();
    Speaker(const Speaker&) = delete;
    Speaker& operator=(const Speaker&) = delete;

    void replay(std::span<const replay::Sound> events, double time, audio::Listener listener, bool paused = false,
                const replay::Motion& motion = {});
    void live();
    bool ok() const { return stream_ != nullptr; }
                                               
    template <class F>
    void with(F&& f) {
        const std::lock_guard lock(mutex_);
        f(mixer_);
    }
    void pause(bool paused);                                
    void pump(float dt);                                               

private:
    void clearQueued(std::unique_lock<std::mutex>& lock);
    static void SDLCALL feed(void* self, SDL_AudioStream* stream, int additional, int total);

    SDL_AudioStream* stream_ = nullptr;
    bool paused_ = false, clearing_ = false;
    std::mutex mutex_;
    audio::Mixer mixer_;
    replay::Audio playback_;
    std::vector<float> buffer_, sink_;
};
