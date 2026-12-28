#pragma once

#include "audio/mixer.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

namespace {

struct Tone : audio::Source {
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
struct Level : audio::Source {
    void render(float* out, int n) override { std::fill(out, out + n, 1.0f); }
};

glm::vec2 rms(audio::Mixer& m, int n = 4800) {
    std::vector<float> s(std::size_t(2 * n));
    m.render(s.data(), n);
    double l = 0.0, r = 0.0;
    for (int i = 0; i < n; ++i) l += double(s[std::size_t(2 * i)]) * s[std::size_t(2 * i)], r += double(s[std::size_t(2 * i + 1)]) * s[std::size_t(2 * i + 1)];
    return {float(std::sqrt(l / n)), float(std::sqrt(r / n))};
}

std::vector<float> take(audio::Source& s, int n) {
    std::vector<float> out(static_cast<std::size_t>(n));
    s.render(out.data(), n);
    return out;
}
float rmsOf(const std::vector<float>& x) {
    double e = 0.0;
    for (const float v : x) e += double(v) * v;
    return float(std::sqrt(e / double(x.size())));
}
float brightness(const std::vector<float>& x) {
    std::vector<float> d(x.size() - 1);
    for (std::size_t i = 1; i < x.size(); ++i) d[i - 1] = x[i] - x[i - 1];
    return rmsOf(d) / std::max(rmsOf(x), 1e-9f);
}
int crossings(const std::vector<float>& x) {
    int n = 0;
    for (std::size_t i = 1; i < x.size(); ++i) n += (x[i - 1] < 0.0f) != (x[i] < 0.0f);
    return n;
}

}
