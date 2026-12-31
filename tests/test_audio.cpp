#include "audio/ambience.hpp"
#include "audio/babble.hpp"
#include "audio/effects.hpp"
#include "audio/jet_mix.hpp"
#include "audio_samples.hpp"
#include "audio/mixer.hpp"
#include "shared_plan.hpp"
#include "hatch_sound.hpp"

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

}              

TEST_CASE("babble: a deterministic, bounded voice in phrases, with the jaw in step") {
    const std::vector<float> a = speak(5, 180.0f, 4.0), b = speak(5, 180.0f, 4.0), c = speak(6, 180.0f, 4.0);
    CHECK(a == b);
    CHECK(a != c);
    double loud = 0.0, quiet = 1.0;
    for (std::size_t w = 0; w + 2400 <= a.size(); w += 2400) {                  
        const double e = rms(a, w, 2400);
        loud = std::max(loud, e), quiet = std::min(quiet, e);
        for (std::size_t i = w; i < w + 2400; ++i) REQUIRE(std::abs(a[i]) <= 1.0f);
    }
    MESSAGE("loudest window rms ", loud);
    CHECK(loud > 0.08);
    CHECK(loud < 0.5);
    CHECK(quiet < 0.01);                           

    Babble jaw(5, 180.0f);
    float open = 0.0f, shut = 1.0f;
    for (double t = 0.0; t < 4.0; t += 0.01) {
        const float o = jaw.openness(t);
        open = std::max(open, o), shut = std::min(shut, o);
        const std::size_t i = std::size_t(t * audio::kRate);
        if (o > 0.5f && i + 480 < a.size()) CHECK(rms(a, i, 480) > 0.01);
    }
    CHECK(open > 0.7f);
    CHECK(shut == 0.0f);
}

TEST_CASE("flame jet builds a sustained hiss with a soft tail") {
    audio::FlameJet jet(42), repeat(42);
    std::vector<float> samples(audio::kRate / 5), identical(samples.size());
    jet.render(samples.data(), int(samples.size()));
    repeat.render(identical.data(), int(identical.size()));
    CHECK(samples == identical);
    const auto at = [](float seconds) { return std::size_t(seconds * audio::kRate); };
    const double steady = rms(samples, at(.035f), at(.04f));
    CHECK(steady > .08);
    CHECK(rms(samples, 0, at(.006f)) < .35 * steady);
    CHECK(rms(samples, at(.155f), at(.04f)) == 0.0);
    CHECK(jet.done());
}

TEST_CASE("babble: a higher pitch crosses zero more often") {
    const auto crossings = [](const std::vector<float>& s) {
        int n = 0;
        for (std::size_t i = 1; i < s.size(); ++i) n += (s[i - 1] < 0.0f) != (s[i] < 0.0f);
        return n;
    };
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

TEST_CASE("mixer: silence, panning by the listener's right, quieter with distance") {
    audio::Mixer m;
    CHECK(rms(m) == glm::vec2(0.0f));
    m.setListener({{0, 0, 0}, {1, 0, 0}});
    const int id = m.play(std::make_unique<Tone>(440.0f), {20, 0, 0}, 1.0f);                 
    rms(m);                     
    glm::vec2 right = rms(m);
    CHECK(right.y > 4.0f * right.x);
    m.move(id, {-20, 0, 0});
    rms(m);
    const glm::vec2 left = rms(m);
    CHECK(left.x > 4.0f * left.y);
    m.move(id, {0, 0, -20});                   
    rms(m);
    const glm::vec2 ahead = rms(m);
    CHECK(ahead.x == doctest::Approx(ahead.y).epsilon(0.01));
    m.move(id, {0, 0, -80});
    rms(m);
    const glm::vec2 far = rms(m);
    CHECK(far.x == doctest::Approx(ahead.x / 4.0f).epsilon(0.05));              
    m.move(id, {0, 0, -200});                   
    rms(m);
    CHECK(rms(m).x < 1e-6f);
    CHECK(audio::distanceGain(1.0f, 150.0f) == 1.0f);
    CHECK(audio::distanceGain(150.0f, 150.0f) == 0.0f);
}

TEST_CASE("mixer: a vehicle engine keeps its relative position at the edge of a large region") {
    const auto engineRms = [](const glm::dvec3& origin, const glm::dvec3& offset) {
        audio::Mixer mixer;
        mixer.setListener({origin, {1, 0, 0}});
        auto engine = std::make_unique<audio::Engine>(42);
        engine->set(2500.0f, 0.8f);
        mixer.play(std::move(engine), origin + offset, 0.76f, 650.0f);
        rms(mixer);
        return rms(mixer);
    };
    const glm::dvec3 seat(0.51, 0, 0);
    const glm::dvec3 exterior(0, 0, -20.0);
    const glm::dvec3 edge(4700000.009, 500, -4800000.0);
    const auto cabin = engineRms({}, seat);
    CHECK(cabin.y > 4.0f * cabin.x);
    CHECK(engineRms(edge, seat) == cabin);
    const auto chase = engineRms(edge, exterior);
    CHECK(chase.x == chase.y);
    CHECK(chase.x > 0.01f);
    CHECK(chase.x < cabin.y * 0.25f);
}

TEST_CASE("mixer: one-shots end and go, gains glide without clicks, the limiter holds") {
    audio::Mixer m;
    m.play(std::make_unique<Tone>(300.0f, 1000));
    m.play(std::make_unique<Tone>(500.0f));
    CHECK(m.voices() == 2);
    rms(m, 2000);
    CHECK(m.voices() == 1);                          
    m.stopAll();
    const int id = m.play(std::make_unique<Level>(), {-10, 0, 0}, 1.0f);
    std::vector<float> s(2048);
    m.render(s.data(), 1024);
    m.move(id, {10, 0, 0});
    m.render(s.data(), 1024);
    float jump = 0.0f;
    for (std::size_t i = 2; i < s.size(); i += 2) jump = std::max(jump, std::abs(s[i] - s[i - 2]));
    CHECK(jump < 0.01f);
    CHECK(s[2046] < 0.05f);                                                           
    m.stop(id);
    for (int k = 0; k < 8; ++k) m.play(std::make_unique<Level>(), 1.0f);                  
    m.render(s.data(), 1024);
    for (const float x : s) CHECK(std::abs(x) <= 1.0f);
}

TEST_CASE("effects: one-shots sound, stay bounded, end, and follow their seed") {
    std::vector<std::unique_ptr<audio::Source>> shots;
    shots.push_back(std::make_unique<audio::Gunshot>(1));
    shots.push_back(std::make_unique<audio::Thump>(1, 0.8f));
    shots.push_back(std::make_unique<audio::Step>(1, 0.0f));
    shots.push_back(std::make_unique<audio::Step>(1, 1.5f));
    shots.push_back(std::make_unique<audio::Knock>(1));
    for (auto& s : shots) {
        const std::vector<float> a = take(*s, audio::kRate);             
        CHECK(s->done());
        float peak = 0.0f;
        for (const float x : a) peak = std::max(peak, std::abs(x));
        CHECK(peak > 0.05f);
        CHECK(peak <= 1.0f);
        CHECK(rmsOf(std::vector<float>(a.end() - 100, a.end())) == 0.0f);                     
    }
    audio::Gunshot g1(7), g2(7), g3(8);
    const auto a = take(g1, 4000), b = take(g2, 4000), c = take(g3, 4000);
    CHECK(a == b);
    CHECK(a != c);
    audio::Thump soft(3, 0.1f), hard(3, 1.0f);
    CHECK(rmsOf(take(hard, 20000)) > 1.5f * rmsOf(take(soft, 20000)));
    for (std::uint64_t seed = 1; seed < 6; ++seed) {
        audio::Step walk(seed, 0.0f), run(seed, 1.0f);
        audio::Knock knock(seed);
        const auto w = take(walk, 4800), k = take(knock, 4800);
        CHECK(brightness(w) * 2.0f < brightness(k));
        CHECK(rmsOf(w) < 1.2f * rmsOf(k));
        CHECK(rmsOf(take(run, 4800)) > 1.3f * rmsOf(w));
    }
    audio::Blast blast(5);
    audio::Thump crash(5, 1.0f);
    const auto bl = take(blast, 4 * audio::kRate), th = take(crash, audio::kRate / 2);
    const std::vector<float> start(bl.begin(), bl.begin() + audio::kRate / 2), late(bl.begin() + 2 * audio::kRate, bl.begin() + 3 * audio::kRate);
    float peak = 0.0f;
    for (const float x : bl) peak = std::max(peak, std::abs(x));
    MESSAGE("blast rms " << rmsOf(start) << " late " << rmsOf(late) << " crash " << rmsOf(th));
    CHECK(rmsOf(start) > 1.3f * rmsOf(th));
    CHECK(brightness(std::vector<float>(start.begin() + audio::kRate / 20, start.end())) < brightness(th));                    
    CHECK(rmsOf(late) > 0.005f);
    CHECK(peak <= 1.0f);
    CHECK(blast.done());
}

TEST_CASE("effects: the engine rises with the revs, louder under load; a squeal by slip") {
    audio::Engine idle(5), high(5);
    idle.set(800.0f, 0.0f);
    high.set(5000.0f, 1.0f);
    take(idle, 3 * audio::kRate), take(high, 3 * audio::kRate);                          
    const auto i = take(idle, audio::kRate), h = take(high, audio::kRate);
    CHECK(crossings(h) > 2 * crossings(i));
    CHECK(rmsOf(h) > 1.5f * rmsOf(i));
    CHECK(rmsOf(i) > 0.01f);                        
    audio::Engine cafe(5), cruiser(5);
    cafe.set(3800, .66f, audio::Engine::Layout::CafeTwin);
    cruiser.set(3800, .66f, audio::Engine::Layout::CruiserTwin);
    const auto a = take(cafe, audio::kRate), b = take(cruiser, audio::kRate);
    CHECK((rmsOf(a) > .08f && rmsOf(a) < .65f));
    CHECK((rmsOf(b) > .08f && rmsOf(b) < .65f));
    CHECK(a != b);
    audio::Squeal still(2), slide(2);
    slide.set(1.0f);
    take(still, audio::kRate), take(slide, audio::kRate);
    CHECK(rmsOf(take(still, 4800)) < 1e-4f);
    CHECK(rmsOf(take(slide, 4800)) > 0.05f);
}

TEST_CASE("ambience: rain ramps up and fades to silence under cover") {
    audio::Rain a(42), b(42);
    CHECK(rmsOf(take(a, 4800)) == 0.f);
    a.set(1.f); b.set(1.f);
    const auto wet = take(a, 2 * audio::kRate);
    CHECK(wet == take(b, int(wet.size())));
    CHECK(rms(wet, audio::kRate, audio::kRate) > .02);
    CHECK(rms(wet, 0, 4800) < .01);
    a.set(0.f);
    take(a, 5 * audio::kRate);
    CHECK(rmsOf(take(a, 4800)) == 0.f);
}

TEST_CASE("ambience: dusk cancels birds, night calls are spaced out and dawn restores birds") {
    audio::Birds voice(42);
    voice.set(1.f);
    take(voice, audio::kRate * 53 / 100);
    voice.setNight(true);
    int last = 0, calls = 0, quiet = 0;
    for (int block = 0; block < 1200; ++block) {
        voice.setNight(true);
        const auto samples = take(voice, audio::kRate / 10);
        if (!block) CHECK(rms(samples, 1200, samples.size() - 1200) == 0.);
        if (block && rmsOf(samples) > .0001f) {
            if (quiet >= 5) {
                CHECK(block - last >= 99);
                CHECK(block - last <= 201);
                last = block;
                ++calls;
            }
            quiet = 0;
        } else ++quiet;
    }
    CHECK(calls >= 5);
    CHECK(calls <= 12);
    voice.setNight(false);
    CHECK(rmsOf(take(voice, audio::kRate)) > .01f);
}

TEST_CASE("ambience: surf by the beach, birds in the country, a hum downtown, wind up high") {
    const town::Plan& plan = plan42();
    const auto at = [&](float x, float z, float up) {
        return audio::ambienceLevels(plan, {x, float(plan.island().ground({x, z})) + up, z});
    };
    const audio::AmbienceLevels beach = at(660.0f, 120.0f, 1.7f), suburb = at(-730.0f, 250.0f, 1.7f),
                                town = at(-150.0f, -170.0f, 1.7f), high = at(-730.0f, 250.0f, 300.0f);
    CHECK(beach.surf > 0.5f);
    CHECK(suburb.surf < 0.1f);
    CHECK(town.birds == 0.f);
    CHECK(suburb.birds == 0.f);
    const auto& runway=plan.airfields().front().centre;
    CHECK(at(float(runway.x),float(runway.y),1.7f).birds==0.f);
    float loudest=0;
    for (int x=-1500;x>=-7500;x-=100) loudest=std::max(loudest,at(float(x),250.f,1.7f).birds);
    CHECK(loudest>0.f);
    CHECK(town.hum > 0.4f);
    CHECK(suburb.hum < 0.2f);
    CHECK(high.wind > 2.0f * suburb.wind);
    CHECK(high.birds < 0.05f);
    std::vector<std::unique_ptr<audio::Ambient>> voices;
    voices.push_back(std::make_unique<audio::Wind>(1));
    voices.push_back(std::make_unique<audio::Surf>(1));
    voices.push_back(std::make_unique<audio::Birds>(1));
    voices.push_back(std::make_unique<audio::Hum>(1));
    for (auto& v : voices) {
        CHECK(rmsOf(take(*v, 4800)) == 0.0f);
        v->set(1.0f);
        const std::vector<float> a = take(*v, 10 * audio::kRate);                                
        CHECK(rmsOf(std::vector<float>(a.begin() + 2 * audio::kRate, a.end())) > 0.01f);
        float peak = 0.0f;
        for (const float x : a) peak = std::max(peak, std::abs(x));
        CHECK(peak < 0.6f);                 
    }
}

TEST_CASE("jet air rush brightens and fluctuates near 800 km/h at constant power") {
    const auto sample = [](float speed) {
        audio::JetEngine jet(42);
        jet.set(.8f, speed);
        std::vector<float> out(audio::kRate * 3);
        jet.render(out.data(), int(out.size()));
        return out;
    };
    auto slow = sample(300), fast = sample(800);
    double low = 1, high = 0;
    for (int i = audio::kRate; i < int(fast.size()); i += 2400) {
        const double level = rms(fast, i, 2400);
        low = std::min(low, level);
        high = std::max(high, level);
    }
    CHECK(high > low * 1.25);
    for (std::size_t i = fast.size() - 1; i > 0; --i) {
        fast[i] -= fast[i - 1];
        slow[i] -= slow[i - 1];
    }
    CHECK(rms(fast, audio::kRate, audio::kRate) > 1.25 * rms(slow, audio::kRate, audio::kRate));
}

TEST_CASE("fighter idle has weight and high speed buffet stays below harsh hiss") {
    const auto sample = [](bool military, float speed) {
        audio::JetEngine jet(42, military);
        jet.set(0.f,speed);
        return take(jet, 2*audio::kRate);
    };
    const auto idle=sample(true,0.f), civil=sample(false,0.f);
    CHECK(rmsOf(idle)>1.5*rmsOf(civil));
    auto fast=sample(true,1300.f);
    const auto level=rmsOf(fast);
    CHECK(level>rmsOf(idle));
    for (std::size_t i=fast.size()-1;i>0;--i) fast[i]-=fast[i-1];
    CHECK(rmsOf(fast)<.55*level);
}

TEST_CASE("fighter power remains audible through the mixer from the cockpit and chase camera") {
    const auto level = [](float range, float throttle, float speed, bool windy=false) {
        audio::Mixer mixer;
        if (windy) {
            auto wind=std::make_unique<audio::Wind>(42);
            wind->set(.8f*3.5f);
            mixer.play(std::move(wind));
        }
        const glm::dvec3 origin(4700000.009, 500, -4800000.0);
        mixer.setListener({origin, {1, 0, 0}});
        const auto at=origin+glm::dvec3(0,0,range);
        const int voice=mixer.play(std::make_unique<audio::JetEngine>(42,true),at,1.25f,850.f);
        const int exhaust=audio::startExhaust(mixer,42,at);
        static_cast<audio::FighterExhaust*>(mixer.source(exhaust))->set(throttle);
        auto* jet = static_cast<audio::JetEngine*>(mixer.source(voice));
        jet->set(throttle, speed);
        rms(mixer, audio::kRate);
        return rms(mixer, audio::kRate).x;
    };
    const float cabinIdle = level(3.5f, 0, 0), chaseIdle = level(25, 0, 0);
    const float cabinPower = level(3.5f, 1, 0), chasePower = level(25, 1, 0);
    const float fast = level(25, 1, 1300), coast = level(25, 0, 1300);
    audio::Wind wind(42);
    wind.set(.8f * 3.5f);
    const auto bed = take(wind, 3 * audio::kRate);
    const auto highWind = rms(bed, audio::kRate, audio::kRate);
    MESSAGE("fighter cockpit idle/power ", cabinIdle, " / ", cabinPower, ", chase idle/power ",
            chaseIdle, " / ", chasePower, ", 1300 km/h power/coast/wind ", fast, " / ", coast, " / ", highWind);
    CHECK(cabinIdle > .23f);
    CHECK(chaseIdle > .17f);
    CHECK(chaseIdle > .7f * cabinIdle);
    CHECK(chaseIdle < cabinIdle);
    CHECK(chasePower > 1.65f * chaseIdle);
    CHECK(cabinPower > .41f);
    CHECK(cabinPower < .53f);
    CHECK(chasePower > .315f);
    CHECK(level(14, 1, 0) > .35f);
    CHECK(fast > 1.35f * coast);
    // At full wind, compare power and idle through the actual limiter.
    // The engine should remain distinct without overpowering the wind.
    const auto windyPower=level(25,1,1300,true), windyIdle=level(25,0,1300,true);
    MESSAGE("chase in full wind, power/idle ",windyPower," / ",windyIdle);
    CHECK(windyPower>1.10f*windyIdle);
    CHECK(windyPower>highWind);
    const auto distant = level(100, 1, 1300);
    MESSAGE("fighter at 100 m, engine with airframe buffet ", distant);
    CHECK(distant < .3f * chasePower);
    CHECK(distant < .30f * highWind);
    CHECK(level(850, 1, 0) == 0.f);
}
