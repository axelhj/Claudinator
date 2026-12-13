                                                                                             
                                                                                               
                                                                                           
                                         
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
                                               
    template <class F>
    void with(F&& f) {
        const std::lock_guard lock(mutex_);
        f(mixer_);
    }
    void pause(bool paused);                                
    void pump(float dt);                                               

private:
    static void SDLCALL feed(void* self, SDL_AudioStream* stream, int additional, int total);

    SDL_AudioStream* stream_ = nullptr;
    bool paused_ = false;
    std::mutex mutex_;
    audio::Mixer mixer_;
    std::vector<float> buffer_, sink_;
};
