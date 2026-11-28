// The sound device (SDL3 audio, app side): one float mono stream at audio::kRate, fed from
// SDL's audio thread. For now it plays one voice, a mission giver's babble; silent if there
// is no device.
#pragma once

#include "audio/babble.hpp"

#include <SDL3/SDL_audio.h>

#include <cstdint>
#include <mutex>
#include <optional>
#include <vector>

class Speaker {
public:
    Speaker();
    ~Speaker();
    Speaker(const Speaker&) = delete;
    Speaker& operator=(const Speaker&) = delete;

    bool ok() const { return stream_ != nullptr; }
    // Who talks (-1: nobody) with what voice; a new talker starts their voice from its start.
    void voice(int who, std::uint64_t seed, float pitch);
    void pause(bool paused);  // the whole device (the menu)

private:
    static void SDLCALL feed(void* self, SDL_AudioStream* stream, int additional, int total);

    SDL_AudioStream* stream_ = nullptr;
    bool paused_ = false;
    int who_ = -1;
    std::mutex mutex_;
    std::optional<audio::Babble> voice_;
    std::vector<float> buffer_;
};
