#include "audio/babble.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace audio {
namespace {

constexpr double kPi = 3.14159265358979323846;

struct Vowel {
    float f1, f2, open;  // formants (Hz), how open the mouth is
};
// a, e, i, o, u, raised a little for a cartoonish voice.
constexpr std::array<Vowel, 5> kVowels{{{920, 1380, 1.0f}, {580, 2180, 0.6f}, {345, 2640, 0.35f},
                                        {575, 1035, 0.8f}, {400, 920, 0.45f}}};

}  // namespace

Babble::Babble(std::uint64_t seed, float pitch) : seed_(seed), pitch_(pitch), f0_(pitch), noise_(rng::hash(seed, 0x401CE)) {}

const Babble::Syllable& Babble::at(double t) {
    while (schedule_.empty() || schedule_.back().start + schedule_.back().length <= t) {
        const std::size_t k = schedule_.size();
        Rng r(rng::hash(seed_, 0xBAB, k));
        Syllable s;
        s.start = schedule_.empty() ? 0.0 : schedule_.back().start + schedule_.back().length;
        // Phrases of 3-8 syllables, then a pause; the voice falls towards a phrase's end.
        int inPhrase = 0;
        for (std::size_t i = k; i > 0 && schedule_[i - 1].voiced; --i) ++inPhrase;
        const int phrase = 3 + int(rng::hash(seed_, 0x9A5E, k - std::size_t(inPhrase)) % 6);
        s.voiced = schedule_.empty() || !schedule_.back().voiced || inPhrase < phrase;
        if (s.voiced) {
            s.length = r.uniform(0.11f, 0.2f);
            s.vowel = r.range(0, int(kVowels.size()) - 1);
            s.consonant = r.chance(0.6f);
            s.tone = r.uniform(0.92f, 1.15f) * (1.0f - 0.03f * float(inPhrase));
        } else {
            s.length = r.uniform(0.25f, 0.5f);
        }
        schedule_.push_back(s);
    }
    // Usually the last one or the one before; search back from the end.
    auto it = std::upper_bound(schedule_.begin(), schedule_.end(), t,
                               [](double v, const Syllable& s) { return v < s.start; });
    return *(it == schedule_.begin() ? it : it - 1);
}

float Babble::envelope(const Syllable& s, double t) const {
    if (!s.voiced) return 0.0f;
    const double u = t - s.start, attack = 0.02, release = 0.05;
    return float(std::clamp(std::min(u / attack, (s.length - u) / release), 0.0, 1.0));
}

float Babble::openness(double t) {
    const Syllable& s = at(t);
    const double vowelFrom = s.consonant ? 0.03 : 0.0;
    return t - s.start < vowelFrom ? 0.15f * envelope(s, t) : envelope(s, t) * kVowels[std::size_t(s.vowel)].open;
}

void Babble::render(float* out, int n) {
    for (int i = 0; i < n; ++i, ++sample_) {
        const double t = double(sample_) / kRate;
        const Syllable& s = at(t);
        const float env = envelope(s, t);
        const Vowel& v = kVowels[std::size_t(s.vowel)];
        // Glides: pitch, then formants, a few milliseconds each.
        const float vibrato = 1.0f + 0.02f * float(std::sin(2.0 * kPi * 5.5 * t));
        f0_ += (pitch_ * s.tone * vibrato - f0_) * 0.002f;
        if (s.voiced) f1_ += (v.f1 - f1_) * 0.003f, f2_ += (v.f2 - f2_) * 0.003f;
        phase_ += double(f0_) / kRate;
        phase_ -= std::floor(phase_);
        // A glottal pulse: a sharp rise and a slower fall.
        const float pulse = phase_ < 0.4 ? float(phase_ / 0.4) : float(1.0 - (phase_ - 0.4) / 0.6);
        float x = (pulse - 0.5f) * env;
        if (s.consonant && t - s.start < 0.035) x += (noise_.uniform() - 0.5f) * 0.6f * float(std::min(1.0, (t - s.start) / 0.005));
        // Two resonators (bandwidth ~90 / 120 Hz), in parallel.
        float y = 0.0f;
        const float fs[2] = {f1_, f2_}, bw[2] = {90.0f, 120.0f}, gain[2] = {1.0f, 0.55f};
        for (int k = 0; k < 2; ++k) {
            const float r = float(std::exp(-kPi * bw[k] / kRate));
            const float b1 = 2.0f * r * float(std::cos(2.0 * kPi * fs[k] / kRate)), b2 = -r * r;
            const float o = (1.0f - r) * x + b1 * y1_[k] + b2 * y2_[k];
            y2_[k] = y1_[k], y1_[k] = o;
            y += o * gain[k];
        }
        out[i] = std::clamp(y * 0.2f, -1.0f, 1.0f);
    }
}

}  // namespace audio
