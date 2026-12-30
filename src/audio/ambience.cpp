#include "audio/ambience.hpp"

#include <algorithm>
#include <cmath>

namespace audio {
namespace {

constexpr double kTwoPi = 6.283185307179586;
constexpr double kDt = 1.0 / kRate;

}              

AmbienceLevels ambienceLevels(const town::Plan& plan, glm::vec3 listener) {
    const glm::dvec2 p(listener.x, listener.z);
    const terrain::Island& island = plan.island();
    const float above = std::max(listener.y - float(island.ground(p)), 0.0f);
    const town::Region r = plan.region(p);
    const bool country = r.hood < 0 || r.green;
    const bool downtown = town::cityAt(plan.hoods(), r, p);
    AmbienceLevels l;
    l.wind = std::clamp(0.15f + above / 150.0f + (country ? 0.1f : 0.0f), 0.0f, 0.8f);
    l.surf = std::clamp(1.0f - float(std::abs(island.shore(p))) / 250.0f, 0.0f, 1.0f) * 0.8f;
    const bool nature = above < 80.f && country && !downtown && plan.zoneAt(p) == grid::Zone::Rural &&
                        !plan.waterReserved(p) && !plan.onAirfield(p, 20.) && !plan.onHarbour(p, 20.);
    if (nature) l.birds = .6f * std::clamp(1.f - above / 80.f, 0.f, 1.f);
    const auto city=std::size_t(r.hood)<plan.hoods().size() ? plan.hoods()[r.hood].town : -1;
    const float centre=island.planetary() ? (std::size_t(city)<plan.towns().size() && plan.towns()[city].city ?
                       float(glm::distance(p,plan.towns()[city].centre)) : 900.f) : float(glm::length(p-grid::kTownCentre));
    l.hum = std::max(downtown ? 0.6f : 0.0f, 0.6f * std::clamp(1.0f - centre / 900.0f, 0.0f, 1.0f));
    return l;
}

void Wind::render(float* out, int n) {
    for (int i = 0; i < n; ++i) {
        if (--untilGust_ <= 0) {                                  
            gustTarget_ = noise_.uniform(0.2f, 1.0f);
            untilGust_ = int(noise_.uniform(1.0f, 4.0f) * float(kRate));
        }
        gust_ += (gustTarget_ - gust_) * 0.00003f;
        const float x = noise();
        const float s = b_(a_(x, 250.0f + 650.0f * gust_), 400.0f + 900.0f * gust_);
        out[i] = s * (0.6f + 1.4f * gust_) * level() * 0.72f;
    }
}

void Rain::render(float* out, int n) {
    for (int i = 0; i < n; ++i) {
        const float amount = level();
        if (amount < .0001f) {
            out[i] = 0.f;
            continue;
        }
        // Broad wash under individual, short splashes on nearby surfaces.
        if (--nextDrop_ <= 0) {
            nextDrop_ = int(noise_.uniform(.006f, .058f) * kRate / (.25f + amount));
            drop_ = noise_.uniform(.08f, .32f);
            pitch_ = noise_.uniform(1100.f, 4100.f);
            decay_ = noise_.uniform(.990f, .997f);
        }
        const float broad = mist_(noise(), 5600.f);
        const float wash = broad - bed_(broad, 320.f);
        const float patter = patter_(noise(), pitch_) * drop_;
        drop_ *= decay_;
        out[i] = amount * (.115f * wash + patter);
    }
}

void Surf::render(float* out, int n) {
    for (int i = 0; i < n; ++i) {
        if (t_ >= next_) {
            wave_ = t_;
            size_ = noise_.uniform(0.6f, 1.0f);
            next_ = t_ + noise_.uniform(6.0f, 10.0f);
        }
        const float u = float(t_ - wave_);
                                              
        const float swell = std::clamp(u / 2.0f, 0.0f, 1.0f), wash = std::exp(-std::max(u - 2.0f, 0.0f) / 1.8f);
        const float env = (0.15f + 0.85f * swell * wash) * size_;
        const float x = noise();
        const float s = b_(a_(x, 300.0f + 1500.0f * env), 2500.0f);
        out[i] = s * env * level() * 1.0f;
        t_ += kDt;
    }
}

void Birds::setNight(bool night) {
    if (night == night_) return;
    night_ = night;
    chirps_.clear();
    tail_ = last_; // Release the last sample without playing any queued notes.
    next_ = t_ + (night ? noise_.uniform(10.f, 20.f) : .5f);
}

void Birds::nightCall() {
    if (noise_.below(2)) {
        // Two low, falling hoots, with a longer, gently quavering reply.
        const float pitch = noise_.uniform(330.f, 440.f);
        chirps_.push_back({t_, .29f, pitch * 1.12f, pitch, 0.f});
        chirps_.push_back({t_ + .49, .63f, pitch, pitch * .86f, 4.f});
    } else {
        const float pitch = noise_.uniform(3850.f, 4650.f);
        const float period = noise_.uniform(.17f, .24f);
        for (int i = 0; i < 4; ++i)
            chirps_.push_back({t_ + period * i, .105f, pitch, pitch * .99f, 32.f});
    }
    next_ = t_ + noise_.uniform(10.f, 20.f);
}

void Birds::song(double from) {
    const int n = 3 + int(noise_.below(6));
    const float base = noise_.uniform(2200.0f, 4200.0f);
    double at = from;
    for (int k = 0; k < n; ++k) {
        const float len = noise_.uniform(0.04f, 0.12f);
        const float f = base * noise_.uniform(0.85f, 1.2f);
        chirps_.push_back({at, len, f, f * noise_.uniform(0.7f, 1.4f), noise_.uniform(0.0f, 1.0f) < 0.4f ? noise_.uniform(25.0f, 45.0f) : 0.0f});
        at += len + noise_.uniform(0.03f, 0.15f);
    }
    next_ = at + noise_.uniform(0.6f, 4.0f);
}

void Birds::render(float* out, int n) {
    for (int i = 0; i < n; ++i) {
        if (t_ >= next_) {
            if (night_) nightCall();
            else song(t_);
        }
        float s = 0.0f;
        for (const Chirp& c : chirps_) {
            const double u = t_ - c.at;
            if (u < 0.0 || u > c.length) continue;
            const double f = c.from + (c.to - c.from) * (u / c.length);
            phase_ += kTwoPi * f * kDt;
            const float env = float(std::sin(3.14159265 * u / c.length));
            const float trill = c.trill > 0.0f ? 0.5f + 0.5f * float(std::sin(kTwoPi * c.trill * u)) : 1.0f;
            s += float(std::sin(phase_)) * env * env * trill;
        }
        std::erase_if(chirps_, [&](const Chirp& c) { return t_ - c.at > c.length; });
        last_ = tail_ + s * (night_ ? .105f : .115f) * level();
        tail_ = std::abs(tail_) < 1e-6f ? 0.f : tail_ * .975f;
        out[i] = last_;
        t_ += kDt;
    }
}

void Hum::render(float* out, int n) {
    for (int i = 0; i < n; ++i) {
        brown_ = std::clamp(brown_ * 0.998f + noise() * 0.03f, -1.0f, 1.0f);
        const float rumble = a_(brown_, 180.0f) * 2.5f;
        float tones = 0.0f;
        for (const double hz : {62.0, 87.0, 119.0})                                    
            tones += float(std::sin(kTwoPi * hz * t_) * (0.6 + 0.4 * std::sin(kTwoPi * 0.13 * hz / 60.0 * t_)));
        out[i] = (rumble + tones * 0.05f) * level() * 0.16f;
        t_ += kDt;
    }
}

}                    
