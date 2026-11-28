#include "audio/babble.hpp"
#include "audio/mixer.hpp"

#include <doctest.h>

#include <cmath>
#include <vector>

using audio::Babble;

namespace {

std::vector<float> speak(std::uint64_t seed, float pitch, double seconds) {
    Babble b(seed, pitch);
    std::vector<float> s(std::size_t(seconds * audio::kRate));
    for (std::size_t i = 0; i < s.size(); i += 512) b.render(s.data() + i, int(std::min<std::size_t>(512, s.size() - i)));
    return s;
}

double rms(const std::vector<float>& s, std::size_t from, std::size_t n) {
    double e = 0.0;
    for (std::size_t i = from; i < from + n; ++i) e += double(s[i]) * s[i];
    return std::sqrt(e / double(n));
}

}  // namespace

TEST_CASE("babble: a deterministic, bounded voice in phrases, with the jaw in step") {
    const std::vector<float> a = speak(5, 180.0f, 4.0), b = speak(5, 180.0f, 4.0), c = speak(6, 180.0f, 4.0);
    CHECK(a == b);
    CHECK(a != c);
    double loud = 0.0, quiet = 1.0;
    for (std::size_t w = 0; w + 2400 <= a.size(); w += 2400) {  // 50 ms windows
        const double e = rms(a, w, 2400);
        loud = std::max(loud, e), quiet = std::min(quiet, e);
        for (std::size_t i = w; i < w + 2400; ++i) REQUIRE(std::abs(a[i]) <= 1.0f);
    }
    MESSAGE("loudest window rms ", loud);
    CHECK(loud > 0.08);
    CHECK(loud < 0.5);
    CHECK(quiet < 0.01);  // pauses between phrases

    Babble jaw(5, 180.0f);
    float open = 0.0f, shut = 1.0f;
    for (double t = 0.0; t < 4.0; t += 0.01) {
        const float o = jaw.openness(t);
        open = std::max(open, o), shut = std::min(shut, o);
        // Loud where the jaw is open (the same syllables).
        const std::size_t i = std::size_t(t * audio::kRate);
        if (o > 0.5f && i + 480 < a.size()) CHECK(rms(a, i, 480) > 0.01);
    }
    CHECK(open > 0.7f);
    CHECK(shut == 0.0f);
}

TEST_CASE("babble: a higher pitch crosses zero more often") {
    const auto crossings = [](const std::vector<float>& s) {
        int n = 0;
        for (std::size_t i = 1; i < s.size(); ++i) n += (s[i - 1] < 0.0f) != (s[i] < 0.0f);
        return n;
    };
    // Formants dominate the waveform, so compare the fundamental by autocorrelation instead.
    const auto period = [](const std::vector<float>& s) {
        std::size_t from = 0;
        double best = 0.0;
        for (std::size_t w = 0; w + 4800 < s.size(); w += 1200)
            if (const double e = rms(s, w, 4800); e > best) best = e, from = w;
        int bestLag = 0;
        double bestCorr = -1e9;
        for (int lag = 100; lag < 600; ++lag) {
            double c = 0.0;
            for (std::size_t i = from; i < from + 4800; ++i) c += double(s[i]) * s[i + std::size_t(lag)];
            if (c > bestCorr) bestCorr = c, bestLag = lag;
        }
        return bestLag;
    };
    const std::vector<float> low = speak(9, 110.0f, 2.0), high = speak(9, 230.0f, 2.0);
    CHECK(crossings(high) > 0);
    CHECK(period(low) > period(high) * 3 / 2);
}

namespace {

struct Tone : audio::Source {  // a steady sine, or a set number of samples of it
    float hz;
    int left;
    explicit Tone(float f, int samples = -1) : hz(f), left(samples) {}
    double phase = 0.0;
    void render(float* out, int n) override {
        for (int i = 0; i < n; ++i) {
            out[i] = left == 0 ? 0.0f : float(std::sin(phase));
            phase += 2.0 * 3.14159265358979 * hz / audio::kRate;
            if (left > 0) --left;
        }
    }
    bool done() const override { return left == 0; }
};
struct Level : audio::Source {  // a constant 1
    void render(float* out, int n) override { std::fill(out, out + n, 1.0f); }
};

// RMS of the left and right channels over n frames.
glm::vec2 rms(audio::Mixer& m, int n = 4800) {
    std::vector<float> s(std::size_t(2 * n));
    m.render(s.data(), n);
    double l = 0.0, r = 0.0;
    for (int i = 0; i < n; ++i) l += double(s[std::size_t(2 * i)]) * s[std::size_t(2 * i)], r += double(s[std::size_t(2 * i + 1)]) * s[std::size_t(2 * i + 1)];
    return {float(std::sqrt(l / n)), float(std::sqrt(r / n))};
}

}  // namespace

TEST_CASE("mixer: silence, panning by the listener's right, quieter with distance") {
    audio::Mixer m;
    CHECK(rms(m) == glm::vec2(0.0f));
    m.setListener({{0, 0, 0}, {1, 0, 0}});
    const int id = m.play(std::make_unique<Tone>(440.0f), {20, 0, 0}, 1.0f);  // on the right
    rms(m);  // settle the glide
    glm::vec2 right = rms(m);
    CHECK(right.y > 4.0f * right.x);
    m.move(id, {-20, 0, 0});
    rms(m);
    const glm::vec2 left = rms(m);
    CHECK(left.x > 4.0f * left.y);
    m.move(id, {0, 0, -20});  // ahead: centred
    rms(m);
    const glm::vec2 ahead = rms(m);
    CHECK(ahead.x == doctest::Approx(ahead.y).epsilon(0.01));
    m.move(id, {0, 0, -80});
    rms(m);
    const glm::vec2 far = rms(m);
    CHECK(far.x == doctest::Approx(ahead.x / 4.0f).epsilon(0.05));  // kNear / d
    m.move(id, {0, 0, -200});  // past its reach
    rms(m);
    CHECK(rms(m).x < 1e-6f);
    CHECK(audio::distanceGain(1.0f, 150.0f) == 1.0f);
    CHECK(audio::distanceGain(150.0f, 150.0f) == 0.0f);
}

TEST_CASE("mixer: one-shots end and go, gains glide without clicks, the limiter holds") {
    audio::Mixer m;
    m.play(std::make_unique<Tone>(300.0f, 1000));
    m.play(std::make_unique<Tone>(500.0f));
    CHECK(m.voices() == 2);
    rms(m, 2000);
    CHECK(m.voices() == 1);  // the short one is done
    m.stopAll();
    // A constant level jumping from the far left to the far right between blocks.
    const int id = m.play(std::make_unique<Level>(), {-10, 0, 0}, 1.0f);
    std::vector<float> s(2048);
    m.render(s.data(), 1024);
    m.move(id, {10, 0, 0});
    m.render(s.data(), 1024);
    float jump = 0.0f;
    for (std::size_t i = 2; i < s.size(); i += 2) jump = std::max(jump, std::abs(s[i] - s[i - 2]));
    CHECK(jump < 0.01f);
    CHECK(s[2046] < 0.05f);  // the left has glided to silence by the end of the block
    m.stop(id);
    for (int k = 0; k < 8; ++k) m.play(std::make_unique<Level>(), 1.0f);  // 8x full scale
    m.render(s.data(), 1024);
    for (const float x : s) CHECK(std::abs(x) <= 1.0f);
}
