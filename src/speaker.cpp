#include "speaker.hpp"

#include <SDL3/SDL_init.h>
#include <SDL3/SDL_log.h>

#include <algorithm>

Speaker::Speaker(bool device) {
    if (!device) return;
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        SDL_Log("no audio: %s", SDL_GetError());
        return;
    }
    const SDL_AudioSpec spec{SDL_AUDIO_F32, 2, audio::kRate};
    stream_ = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, &Speaker::feed, this);
    if (!stream_) {
        SDL_Log("no audio device: %s", SDL_GetError());
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        return;
    }
    SDL_ResumeAudioStreamDevice(stream_);
}

Speaker::~Speaker() {
    if (!stream_) return;
    SDL_DestroyAudioStream(stream_);                             
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
}

void Speaker::clearQueued(std::unique_lock<std::mutex>& lock) {
    if (!stream_) return;
    // SDL can hold its stream lock while calling feed. Release the mixer
    // lock first, and keep both sample clocks still until old audio is gone.
    clearing_=true;
    lock.unlock();
    SDL_ClearAudioStream(stream_);
    lock.lock();
    clearing_=false;
}

void Speaker::replay(std::span<const replay::Sound> events,double time,audio::Listener listener,bool paused,
                     const replay::Motion& motion) {
    std::unique_lock lock(mutex_);
    if (playback_.update(events,time,listener,paused,motion)) clearQueued(lock);
}

void Speaker::live() {
    if (!playback_.active()) return; // Only the game thread switches modes.
    std::unique_lock lock(mutex_);
    playback_.live();
    clearQueued(lock);
}

void Speaker::pause(bool paused) {
    if (!stream_ || paused == paused_) return;
    paused_ = paused;
    if (paused) SDL_PauseAudioStreamDevice(stream_);
    else SDL_ResumeAudioStreamDevice(stream_);
}

void Speaker::pump(float dt) {
    if (stream_) return;
    const int frames = std::clamp(int(dt * float(audio::kRate)), 0, audio::kRate / 4);
    sink_.resize(std::size_t(2 * frames));
    const std::lock_guard lock(mutex_);
    playback_.render(mixer_,sink_.data(),frames);
}

void SDLCALL Speaker::feed(void* self, SDL_AudioStream* stream, int additional, int) {
    Speaker& s = *static_cast<Speaker*>(self);
    const int frames = additional / int(2 * sizeof(float));
    if (frames <= 0) return;
    s.buffer_.resize(std::size_t(2 * frames));
    {
        const std::lock_guard lock(s.mutex_);
        if (s.clearing_) std::fill(s.buffer_.begin(),s.buffer_.end(),0.f);
        else s.playback_.render(s.mixer_,s.buffer_.data(),frames);
    }
    SDL_PutAudioStreamData(stream, s.buffer_.data(), frames * int(2 * sizeof(float)));
}
