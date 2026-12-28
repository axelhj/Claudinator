#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <random>

constexpr int rate = 48000;
constexpr double tau = 6.283185307179586;

struct LowPass {
    float y = 0;
    float operator()(float x, float hz) {
        return y += (1 - std::exp(float(-tau) * hz / rate)) * (x - y);
    }
};

enum Effect { Blast, Rifle, Launch, Rotor, Flyby };

bool generate(const char* path, Effect effect, int samples) {
    std::ofstream out(path, std::ios::binary);
    auto le = [&](std::uint32_t value, int bytes = 4) {
        for (int i = 0; i < bytes; ++i) out.put(char(value >> (8*i)));
    };
    out << "RIFF";
    le(36 + samples*2);
    out << "WAVEfmt ";
    le(16); le(1,2); le(1,2); le(rate); le(rate*2); le(2,2); le(16,2);
    out << "data";
    le(samples*2);

    std::minstd_rand rng(42);
    LowPass boom1, boom2, tail;
    double phase = 0;
    for (int i = 0; i < samples; ++i) {
        const float t = float(i) / rate;
        const float n = float(2.0 * rng() / rng.max() - 1.0);
        float value=0;
        if (effect==Blast) {
            const float crack = n * std::exp(-t / 0.012f) * 0.8f;
            const float boom = boom2(boom1(n, 220), 220) * std::exp(-t / 0.35f) * 9;
            phase += tau * (32 + 70 * std::exp(-t / 0.15)) / rate;
            const float sub = float(std::sin(phase)) * std::exp(-t / 0.5f) * 0.8f;
            const float rumble = tail(n, 140) * std::exp(-t / 1.1f) * 3.5f * std::min(t / 0.1f, 1.f);
            value = crack + boom + sub + rumble;
        } else if (effect==Rifle) {
            const float age=t-(t>=0.21f ? 0.21f : t>=0.095f ? 0.095f : 0.f);
            phase += tau*(49 + 130*std::exp(-age/0.04))/rate;
            value = n*std::exp(-age/0.006f)*0.85f
                + boom1(n, 900)*std::exp(-age/0.09f)*1.6f
                + float(std::sin(phase))*std::exp(-age/0.08f)*0.35f;
        } else if (effect==Launch) {
            phase += tau*(72+180*std::exp(-t/0.04))/rate;
            value = (float(std::sin(phase))*0.6f+boom1(n,400)*2.1f)*std::exp(-t/0.14f)
                + tail(n,1900)*std::exp(-t/0.21f);
        } else if (effect==Rotor) {
            phase += tau*(144 + 15*std::sin(7*t) - 24*t)/rate;
            const float pulse = 0.48f+0.18f*std::sin(88*t);
            value = pulse*float(std::sin(phase)+0.4*std::sin(2.04*phase)+0.25*std::sin(3*phase))
                + boom1(n,900)*0.5f;
        } else {
            const float pass = 1.f/(1.f+10.f*(t-0.8f)*(t-0.8f));
            phase += tau*(620-180*std::tanh(6*(t-0.8)))/rate;
            value = pass*(boom1(n,300)*3.1f + tail(n,3800)*0.62f + float(std::sin(phase))*0.09f);
        }
        const float fade = effect==Rotor || effect==Flyby ? 0.23f : 0.02f;
        const float envelope = std::min({1.f,t/(fade*0.2f),(samples-1-i)/(rate*fade)});
        le(std::int16_t(std::clamp(value*envelope,-1.f,1.f)*32767),2);
    }
    out.close();
    return bool(out);
}

int main(int argc, char** argv) {
    if (argc!=6) return 1;
    return generate(argv[1], Blast, rate*7/2) && generate(argv[2], Rifle, rate*4/5)
        && generate(argv[3], Launch, rate) && generate(argv[4], Rotor, rate*6/5)
        && generate(argv[5], Flyby, rate*2) ? 0 : 1;
}
