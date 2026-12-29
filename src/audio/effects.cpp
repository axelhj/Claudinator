#include "audio/effects.hpp"

#include <algorithm>
#include <cmath>

namespace audio {
namespace {

constexpr double kTwoPi = 6.283185307179586;
constexpr float kDt = 1.0f / float(kRate);

float decay(float t, float tau) { return std::exp(-t / tau); }

// Times in milliseconds. Restore firing as each gearbox finishes its
// torque interruption. The cruiser rolls off and reapplies more gently.
struct TwinShift {
    int fade, cut, bite, tail;
    float residual, bark;
    int samples() const { return (cut+bite+tail)*kRate/1000; }
    float gain(int remaining) const {
        const float ms = (samples()-remaining)*(1000.f/kRate);
        if (ms < cut) return std::lerp(1.f,residual,std::min(ms/fade,1.f));
        if (ms < cut+bite) return std::lerp(residual,bark,(ms-cut)/bite);
        return std::lerp(bark,1.f,(ms-cut-bite)/tail);
    }
};
TwinShift twinShift(Engine::Layout layout) {
    using Layout = Engine::Layout;
    if (layout == Layout::CruiserTwin) return {24,120,43,85,.43f,1.08f};
    if (layout == Layout::CafeTwin) return {10,100,19,62,.24f,1.19f};
    if (layout == Layout::CafeSportTwin) return {4,80,8,45,.11f,1.34f};
    return {};
}

}              

void JetEngine::render(float* out, int n) {
    const float speed = std::clamp((speed_ - 470.0f) / 660.0f, 0.0f, 1.0f);
    for (int i = 0; i < n; ++i) {
        spool_ += (demand_ - spool_) * (3.4f * kDt);
        rush_ += (speed - rush_) * (9.0f * kDt);
        const float noise = noise_.uniform(-1.0f, 1.0f);
        const float gust = std::clamp(54.0f * gust_(noise, 2.1f) + 9.0f * flutter_(noise, 19.0f), -.7f, .7f);
        const float pressure = rush_ * (1.0f + gust);
        // Low combustion noise and a much quieter shaft tone. Pressure
        // changes the depth of the buffeting without raising its pitch.
        const float rumble = rumble_(noise, 115.f + 65.f*spool_);
        const float exhaust = exhaust_(noise, 740.f + 510.f*spool_);
        const float core = body_(exhaust + 2.2f*rumble, 1500.f);
        const float air = hiss_(noise, 1850.f + 900.f*rush_) - low_(noise, 220.f);
        const float buffet = buffet_(noise, 320.f);
        phase_ += kTwoPi * (97. + 206.*spool_ + 5.*gust) * kDt;
        if (phase_ >= kTwoPi) phase_ -= kTwoPi;
        const float shaft = float(std::sin(phase_) + .32*std::sin(3.*phase_));
        const float idle = fighter_ ? .49f : .27f;
        const float thrust = (idle + .32f*spool_)*(1.f + .18f*gust);
        const float roar = thrust*core + .013f*shaft + pressure*(.84f*air + 1.15f*buffet);
        out[i] = canopy_(roar / std::sqrt(1.f + roar*roar), 5400.f);
    }
}

void OneShot::render(float* out, int n) {
    for (int i = 0; i < n; ++i) {
        out[i] = t_ < length_ ? sample(float(t_)) : 0.0f;
        t_ += kDt;
    }
}

GlassBreak::GlassBreak(std::uint64_t seed) : OneShot(seed,1.35f) {
    Rng rng(rng::hash(seed,0x7291));
    for (auto& chip : chips_) {
        // Many cracks in the first instant, then a shower of separate
        // small impacts as fragments from higher in the pane hit the floor.
        const float u=rng.uniform();
        chip.delay=1.13f*u*u;
        chip.duration=rng.uniform(.035f,.17f);
        chip.gain=rng.uniform(.056f,.18f)*(1.f-.54f*chip.delay);
        chip.rate=float(kTwoPi)*rng.uniform(1700.f,8900.f);
    }
}

float GlassBreak::sample(float t) {
    const float n=noise();
    const float sharp=hiss_(n,11700.f)-dull_(n,1750.f);
    float signal=1.35f*rumble_(n,630.f)*decay(t,.057f);
    signal+=sharp*(1.07f*decay(t,.037f)+.23f*decay(t,.24f));
    for (const auto& chip : chips_) {
        const float age=t-chip.delay;
        if (age<0.f || age>=chip.duration) continue;
        const float envelope=1.f-age/chip.duration;
        const float ring=std::sin(age*chip.rate)+.33f*std::sin(age*chip.rate*1.73f);
        signal+=chip.gain*envelope*envelope*(ring+sharp*(age<.008f ? 1.65f : .22f));
    }
    return signal/std::sqrt(1.f+signal*signal);
}

Gunshot::Gunshot(std::uint64_t seed, float pitch) : OneShot(seed, 0.9f / pitch), pitch_(pitch) {}

float Gunshot::sample(float t) {
    t *= pitch_;
    const float n = noise();
    const float crack = n * decay(t, 0.006f) * 0.9f;
    const float boom = boom_(n, 900.0f) * decay(t, 0.09f) * 1.6f;
    phase_ += kTwoPi * (45.0 + 90.0 * std::exp(-t / 0.05)) * pitch_ * kDt;                         
    const float thud = float(std::sin(phase_)) * decay(t, 0.12f) * 0.45f;
    const float tail = tail_(n, 500.0f) * decay(t, 0.3f) * 0.35f * std::min(t / 0.02f, 1.0f);
    return std::clamp(crack + boom + thud + tail, -1.0f, 1.0f);
}

FlameJet::FlameJet(std::uint64_t seed) : OneShot(seed, 0.145f) {}

float FlameJet::sample(float t) {
    const float noiseSample = noise();
    const float air = upper_(noiseSample, 2850.0f) - lower_(noiseSample, 190.0f);
    const float pulse = 0.85f + 2.4f * flutter_(noiseSample, 45.0f);
    const float envelope = std::clamp(t / 0.027f, 0.0f, 1.0f) * std::clamp((0.145f - t) / 0.065f, 0.0f, 1.0f);
    return air * envelope * pulse;
}

Thump::Thump(std::uint64_t seed, float strength) : OneShot(seed, 0.9f), strength_(std::clamp(strength, 0.0f, 1.0f)) {
    Rng r(rng::hash(seed, 0x7409));
    ring_[0] = r.uniform(380.0f, 520.0f);
    ring_[1] = ring_[0] * r.uniform(2.3f, 2.9f);
    ring_[2] = ring_[0] * r.uniform(4.1f, 5.3f);
}

float Thump::sample(float t) {
    const float body = low_(noise(), 260.0f) * decay(t, 0.07f) * 2.2f;
    const float sub = float(std::sin(kTwoPi * 55.0 * t)) * decay(t, 0.15f) * 0.6f;
    float clank = 0.0f;
    for (int k = 0; k < 3; ++k) clank += float(std::sin(kTwoPi * ring_[k] * t)) * decay(t, 0.18f / float(k + 1)) / float(k + 2);
    return std::clamp((body + sub + clank * 0.5f * strength_) * (0.35f + 0.65f * strength_), -1.0f, 1.0f);
}

Blast::Blast(std::uint64_t seed) : OneShot(seed, 3.5f) {}

float Blast::sample(float t) {
    const float n = noise(), attack = std::min(t / 0.004f, 1.0f);
    const float crack = n * decay(t, 0.012f) * 0.8f;
    const float boom = boom2_(boom_(n, 220.0f), 220.0f) * decay(t, 0.35f) * 9.0f;
    phase_ += kTwoPi * (32.0 + 70.0 * std::exp(-t / 0.15)) * kDt;
    const float sub = float(std::sin(phase_)) * decay(t, 0.5f) * 0.8f;
    const float tail = tail_(n, 140.0f) * decay(t, 1.1f) * 3.5f * std::min(t / 0.1f, 1.0f);
    return std::clamp((crack + boom + sub + tail) * attack, -1.0f, 1.0f);
}

Step::Step(std::uint64_t seed, float weight) : OneShot(seed, 0.22f) {
    Rng r(rng::hash(seed, 0x57E9));
    gain_ = (0.18f + 0.14f * std::min(weight, 1.5f)) * r.uniform(0.85f, 1.1f);
    heel_ = r.uniform(95.0f, 135.0f);
    scuffAt_ = r.uniform(0.025f, 0.05f);
}

                                                                                              
                                                                      
float Step::sample(float t) {
    const float n = noise(), attack = std::min(t / 0.006f, 1.0f);
    phase_ += kTwoPi * heel_ * (0.8 + 0.2 * std::exp(-t / 0.03)) * kDt;
    const float thud = float(std::sin(phase_)) * decay(t, 0.035f) * 0.7f + low2_(low_(n, 320.0f), 320.0f) * decay(t, 0.03f) * 4.0f;
    const float band = hiss_(n, 2500.0f) - hissLow_(n, 600.0f);
    const float u = t - scuffAt_;
    const float scuff = u > 0.0f ? band * std::min(u / 0.015f, 1.0f) * decay(u, 0.04f) * 0.12f : 0.0f;
    return std::clamp((thud * attack + scuff) * gain_, -1.0f, 1.0f);
}

Knock::Knock(std::uint64_t seed) : OneShot(seed, 0.14f) {
    Rng r(rng::hash(seed, 0xC1A7));
    gain_ = 0.5f * r.uniform(0.8f, 1.1f);
    cutoff_ = r.uniform(700.0f, 1300.0f);
}

float Knock::sample(float t) {
    const float attack = std::min(t / 0.003f, 1.0f);
    return low2_(low_(noise(), cutoff_), cutoff_) * attack * decay(t, 0.025f) * gain_ * 3.0f;
}

Engine::Engine(std::uint64_t seed) : noise_(rng::hash(seed, 0xE461)) { detune_ = noise_.uniform(0.94f, 1.06f); }

void Engine::set(float rpm, float load, Layout layout, int gear) {
    // Don't play a change when first attaching a voice to a moving bike.
    if (layout != layout_) {
        shift_ = 0;
        if (layout==Layout::ElectricCart) rpmNow_=rpm;
    }
    else if (gear_ > 0 && gear > gear_ && loadNow_ > .2f)
        shift_ = layout == Layout::SportFour ? kRate / 8 : twinShift(layout).samples();
    gear_ = gear;
    layout_ = layout;
    rpm_ = rpm;
    load_ = load;
}

float Engine::sportSample(double p) {
    // An even-fire inline four fires every 180 crank degrees. The four
    // runners feed the collector in 1-3-4-2 order over two revolutions.
    constexpr float runners[] = {1.f, .82f, .94f, .76f};
    const int beat = int(p / kTwoPi) & 3;
    const float pulse = float(std::sin(p) / (1.18 - .89 * std::cos(p)));
    const float stroke = pulse * runners[beat] * firing_;
    const float crank = float(.68 * std::sin(.5*p) + .42 * std::sin(.25*p) + .27 * std::sin(.75*p));
    const float air = throat_(noise_.uniform(-1.f, 1.f), 600.f + .21f*rpmNow_);
    float ignition = 1.f;
    if (shift_ > 0) {
        // Fade out combustion, keep the crank spinning, then let the
        // first few firing pulses bark as the next gear takes the load.
        const float ms = (kRate/8 - shift_--) * (1000.f / kRate);
        ignition = 1.f - .92f*std::min(ms/3.f, 1.f) + 1.24f*std::clamp((ms-72.f)/8.f, 0.f, 1.f)
                         - .32f*std::clamp((ms-80.f)/45.f, 0.f, 1.f);
    }
    const float intake = air * (.24f + .62f*loadNow_) * (.44f + std::abs(stroke));
    const float pipes = (1.06f + .46f*loadNow_)*stroke + intake;
    // Emphasise the crank and four-stroke cycle through the middle of
    // the rev range. Leave the firing peaks, shift cut and top end intact.
    const float mid = std::clamp(std::min((rpmNow_-2300.f)/2400.f,(10900.f-rpmNow_)/2900.f),0.f,1.f);
    const float boost = mid*mid*(3.f-2.f*mid)*(.26f+.21f*loadNow_);
    const float body = crank * (.28f + .72f*ignition + boost*ignition);
    const float exhaust = low_(body + ignition*pipes, 480.f + .17f*rpmNow_ + 1860.f*loadNow_);
    return (.94f-.085f*boost) * std::tanh(exhaust * (.32f + .62f*loadNow_));
}

void Engine::render(float* out, int n) {
    const bool sport = layout_ == Layout::SportFour;
    const bool v8 = layout_ == Layout::V8;
    const auto change = twinShift(layout_);
    const bool twin = change.cut > 0;
    const float rpmResponse = sport || layout_ == Layout::CafeSportTwin ? .0012f :
                              layout_ == Layout::CafeTwin ? .00085f : .0004f;
    const double perRev = layout_==Layout::KartSingle ? .5 : twin ? 1.0 : v8 ? 4.0 : 2.0;
    const double cycle = kTwoPi * (v8 ? 8.0 : sport ? 4.0 : 2.0);
    for (int i = 0; i < n; ++i) {
        rpmNow_ += (rpm_ - rpmNow_) * rpmResponse;
        loadNow_ += (load_ - loadNow_) * 0.0004f;
        const double f = rpmNow_ / 60.0 * perRev * (sport ? 1. : detune_);
        const double previous = phase_;
        phase_ += kTwoPi * f * kDt;
        if (phase_ >= cycle) phase_ -= cycle;
        if (sport) {
            // Vary pressure once per ignition. Closed-throttle exhaust
            // burbles more unevenly than a sustained full-power pull.
            if (int(previous/kTwoPi) != int(phase_/kTwoPi))
                firing_ = 1.f + (.54f - .43f*loadNow_) * noise_.uniform(-1.f, 1.f);
            out[i] = sportSample(phase_);
            continue;
        }
        const double p = phase_;
        float s, load = loadNow_;
        if (layout_==Layout::ElectricCart) {
            // Whine follows the motor, wheel noise dies away at a stop.
            const float spin=std::clamp((rpmNow_-12.f)/4800.f,0.f,1.f);
            const float motor=float(.7*std::sin(3*p)+.24*std::sin(6*p)+.06*std::sin(13*p));
            const float roll=throat_(noise_.uniform(-1.f,1.f),420.f+640.f*spin);
            out[i]=std::sqrt(spin)*(motor*(.049f+.12f*load)+roll*.21f);
            continue;
        }
        if (layout_==Layout::KartSingle) {
            // One short combustion pulse every two crank revolutions.
            const float pulse=float(std::sin(p)/(1.11-std::cos(p)));
            const float rasp=throat_(noise_.uniform(-1.f,1.f),1400.f+.33f*rpmNow_);
            const float pipe=pulse*(.54f+.44f*rasp)+float(.31*std::sin(4*p)+.21*std::sin(7*p));
            out[i]=.82f*std::tanh(low_(pipe,1000.f+1900.f*load)*(.42f+load));
            continue;
        }
        if (twin) {
            // Two exhaust pulses per 720 crank degrees, with unequal intervals.
            const double offset = kTwoPi * (layout_ == Layout::CruiserTwin ? 315.0 : 270.0) / 720.0;
            const auto pulse = [](double q) { return std::sin(q) / (1.12 - std::cos(q)); };
            const double throb = pulse(.5*p) + .91*pulse(.5*p-offset);
            s = float(.86*throb + .25*std::sin(3*p) + .14*std::abs(throb)*noise_.uniform(-1.f,1.f));
            if (shift_ > 0) {
                // Keep the crank turning through the cut. Unload the
                // exhaust filter until the clutch takes the next gear.
                const float firing = change.gain(shift_--);
                const float engaged = std::min(firing,1.f);
                s = firing*s + (1.f-engaged)*.34f*float(std::sin(.5*p));
                load *= engaged;
            }
        } else if (v8) {
            // Eight firings over two crank turns. Uneven spacing within a
            // bank gives the exhaust a growl under the regular firing tone.
            constexpr float bank[]={1,-1,1,1,-1,1,-1,-1};
            const double beat=p/kTwoPi;
            const float edge=float(std::sin(p)/(1.17-.73*std::cos(p)));
            const float pulse=bank[int(beat)&7]*float(std::sin(.5*p));
            const float growl=float(.82*std::sin(.5*p)+.64*std::sin(.25*p)+.36*std::sin(.375*p));
            const float intake=throat_(noise_.uniform(-1.f,1.f),420.f+.19f*rpmNow_);
            const float bark=(.37f+.54f*loadNow_)*edge+(.56f+.26f*loadNow_)*pulse;
            s=growl+bark+(.12f+.60f*loadNow_)*intake*(.55f+std::abs(edge));
            const float exhaust=low_(s,520.f+1900.f*loadNow_+.14f*rpmNow_);
            out[i]=.97f*std::tanh(exhaust*(.29f+.60f*loadNow_));
            continue;
        } else {
            s = float(std::sin(p) + 0.6 * std::sin(2.0 * p) + 0.35 * std::sin(3.0 * p) +
                      (.3 + .35*loadNow_) * std::sin(.5*p));
        }
        const float bright = 250.0f + 1400.0f * load + rpmNow_ * 0.15f;
        out[i] = std::clamp(low_(s, bright) * (0.22f + 0.3f * load), -1.0f, 1.0f);
    }
}

Squeal::Squeal(std::uint64_t seed) : noise_(rng::hash(seed, 0x5C3A)) { hz_ = noise_.uniform(780.0f, 980.0f); }

void Squeal::render(float* out, int n) {
    for (int i = 0; i < n; ++i) {
        level_ += (std::clamp(slip_, 0.0f, 1.0f) - level_) * 0.0008f;
        wobble_ += kTwoPi * 6.0 * kDt;
        phase_ += kTwoPi * (hz_ + 35.0 * std::sin(wobble_)) * kDt;
        const float tone = float(std::sin(phase_) + 0.3 * std::sin(2.0 * phase_));
        const float n0 = noise_.uniform(-1.0f, 1.0f);
        const float hiss = a_(n0, 3000.0f) - b_(n0, 1200.0f);                    
        out[i] = std::clamp((tone * 0.5f + hiss * 0.8f) * level_ * 0.45f, -1.0f, 1.0f);
    }
}

Rumble::Rumble(std::uint64_t seed) : noise_(rng::hash(seed, 0x7A1B)) {}

void Rumble::render(float* out, int n) {
    for (int i = 0; i < n; ++i) {
        v_ += (speed_ - v_) * 0.00005f;
        const float pace = std::clamp(v_ / 83.0f, 0.0f, 1.0f);
        const float n0 = noise_.uniform(-1.0f, 1.0f);
        const float roll = a_(n0, 120.0f + 500.0f * pace) * 2.2f;                             
        const float hiss = n0 - b_(n0, 2500.0f);
        beat_ += kTwoPi * (v_ / 25.0f) * kDt;                                              
        const float thud = 0.75f + 0.25f * float(std::sin(beat_));
        whine_ += kTwoPi * (200.0 + 900.0 * pace) * kDt;
        const float tone = float(std::sin(whine_)) * 0.08f;
        const float level = 0.15f + 0.85f * pace;
        out[i] = std::clamp((roll * thud + hiss * 0.12f * pace + tone) * level * 0.5f, -1.0f, 1.0f);
    }
}

}                    
