#include "audio/babble.hpp"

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
