#include "speaker.hpp"

#include <SDL3/SDL_init.h>
#include <SDL3/SDL_log.h>

#include <algorithm>

Speaker::Speaker() {
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        SDL_Log("no audio: %s", SDL_GetError());
        return;
    }
    const SDL_AudioSpec spec{SDL_AUDIO_F32, 1, audio::kRate};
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
    SDL_DestroyAudioStream(stream_);  // stops the callback first
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
}

void Speaker::voice(int who, std::uint64_t seed, float pitch) {
    if (who == who_) return;
    who_ = who;
    const std::lock_guard lock(mutex_);
    if (who >= 0) voice_.emplace(seed, pitch);
    else voice_.reset();
}

void Speaker::pause(bool paused) {
    if (!stream_ || paused == paused_) return;
    paused_ = paused;
    if (paused) SDL_PauseAudioStreamDevice(stream_);
    else SDL_ResumeAudioStreamDevice(stream_);
}

void SDLCALL Speaker::feed(void* self, SDL_AudioStream* stream, int additional, int) {
    Speaker& s = *static_cast<Speaker*>(self);
    const int n = additional / int(sizeof(float));
    if (n <= 0) return;
    s.buffer_.assign(std::size_t(n), 0.0f);
    {
        const std::lock_guard lock(s.mutex_);
        if (s.voice_) s.voice_->render(s.buffer_.data(), n);
    }
    SDL_PutAudioStreamData(stream, s.buffer_.data(), n * int(sizeof(float)));
}
