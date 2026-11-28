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
    SDL_DestroyAudioStream(stream_);  // stops the callback first
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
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
    with([&](audio::Mixer& m) { m.render(sink_.data(), frames); });
}

void SDLCALL Speaker::feed(void* self, SDL_AudioStream* stream, int additional, int) {
    Speaker& s = *static_cast<Speaker*>(self);
    const int frames = additional / int(2 * sizeof(float));
    if (frames <= 0) return;
    s.buffer_.resize(std::size_t(2 * frames));
    {
        const std::lock_guard lock(s.mutex_);
        s.mixer_.render(s.buffer_.data(), frames);
    }
    SDL_PutAudioStreamData(stream, s.buffer_.data(), frames * int(2 * sizeof(float)));
}
