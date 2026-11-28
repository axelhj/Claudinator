// A sound (pure, no SDL): something that renders mono samples at kRate, for the mixer
// (mixer.hpp). One-shots say when they are done; continuous ones never are.
#pragma once

namespace audio {

inline constexpr int kRate = 48000;  // samples per second

class Source {
public:
    virtual ~Source() = default;
    // Writes the next n samples (about [-1, 1]).
    virtual void render(float* out, int n) = 0;
    virtual bool done() const { return false; }
};

}  // namespace audio
