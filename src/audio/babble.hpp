// Gibberish speech (pure, no SDL): a mission giver's voice. Syllables (a vowel, often after a
// noisy consonant) come in phrases with pauses; the voice is a pulse train at the speaker's
// pitch, with intonation and vibrato, through two vowel formant resonators. Everything follows
// from the seed, and openness() gives the same syllables for the jaw (Animator talk layer).
#pragma once

#include "rng.hpp"

#include <cstdint>
#include <vector>

namespace audio {

inline constexpr int kRate = 48000;  // samples per second (mono)

class Babble {
public:
    Babble(std::uint64_t seed, float pitch);  // pitch: Hz of the voice (about 90-300)

    // The next n samples, in [-1, 1].
    void render(float* out, int n);
    // How open the mouth is t seconds from the start (0 shut .. 1 wide).
    float openness(double t);
    float pitch() const { return pitch_; }

private:
    struct Syllable {
        double start = 0.0, length = 0.0;
        int vowel = 0;
        bool voiced = false;     // false: a pause between phrases
        bool consonant = false;  // a noise burst before the vowel
        float tone = 1.0f;       // pitch factor (intonation)
    };
    const Syllable& at(double t);  // grows the schedule as far as t
    float envelope(const Syllable& s, double t) const;

    std::uint64_t seed_;
    float pitch_;
    std::vector<Syllable> schedule_;
    // Synth state.
    std::int64_t sample_ = 0;
    double phase_ = 0.0;
    float f0_ = 0.0f;  // glides towards the syllable's pitch
    float y1_[2] = {}, y2_[2] = {};  // the two resonators
    float f1_ = 700.0f, f2_ = 1200.0f;  // formants, gliding
    Rng noise_;
};

}  // namespace audio
