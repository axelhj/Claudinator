#pragma once

#include "daylight.hpp"
#include "gen/tree_look.hpp"
#include "rng.hpp"

#include <glm/common.hpp>

namespace weather {

enum class Mode { Auto, Clear, Rain, Snow, Sunshine, Scattered, Overcast };

constexpr Mode nextMode(Mode mode) {
    if (mode == Mode::Rain) return Mode::Snow;
    if (mode == Mode::Snow) return Mode::Sunshine;
    if (mode == Mode::Sunshine) return Mode::Scattered;
    if (mode == Mode::Scattered) return Mode::Overcast;
    if (mode == Mode::Overcast) return Mode::Auto;
    return Mode::Rain;
}

inline bool flareIgnition(gen::TreeSeason season,Mode mode,float snowfall) {
    return season!=gen::TreeSeason::Winter && mode!=Mode::Snow && snowfall<=0.f;
}

inline bool icyRoads(gen::TreeSeason season,Mode mode) {
    return mode==Mode::Snow || (mode==Mode::Auto && season==gen::TreeSeason::Winter);
}

inline glm::vec4 forecast(gen::TreeSeason season, Mode mode, std::uint64_t seed, double seconds, bool desert=false, bool jungle=false) {
    const bool winter = season == gen::TreeSeason::Winter;
    const bool autumn = season == gen::TreeSeason::Autumn;
    const bool spring = season == gen::TreeSeason::Spring;
    const float cloud=winter ? .63f : autumn ? .51f : 0.f;
    const float gloom=mode==Mode::Auto ? .55f*cloud : cloud;
    glm::vec4 sky(winter || mode == Mode::Snow ? 1.f : 0.f, 0.f, gloom, 0.f);
    if (mode == Mode::Clear) return sky;
    if (mode == Mode::Sunshine) return {sky.x, 0.f, 0.f, 0.f};
    if (mode == Mode::Scattered) return {sky.x, 0.f, .06f, 0.f};
    if (mode == Mode::Overcast) return {sky.x, 0.f, .94f, 0.f};
    if (mode == Mode::Snow) return {1, 0, .91f, 1};
    if (mode == Mode::Rain) return {sky.x, 1, .95f, 0};

    const double t = seconds + (winter ? 80. : autumn ? 55. : spring ? 20. : 0.);
    // Keep individual showers short and leave more clear sky between them.
    constexpr double period=350.;
    const auto front=std::int64_t(std::floor(t/period));
    // Most fronts pass over the dry interior without breaking. Keep the
    // ordinary cloud and rain envelopes for the occasional passing shower.
    if (desert && rng::hash(seed,front,0xA81D)%12!=0) return sky;
    const auto along = float(t - double(front) * period);
    Rng rng(rng::hash(seed, front, 0x5C0D));
    const float wet=jungle && !winter ? 1.f : 0.f;
    const float start = rng.uniform(110.f, 122.f)-28.f*wet;
    const float end = rng.uniform(151.f, 166.f) + 10.f*wet + (autumn || winter ? 10.f : 0.f);
    const auto band = [along](float a, float b, float edge) {
        return glm::smoothstep(a - edge, a, along) * (1.f - glm::smoothstep(b, b + edge, along));
    };
    const float peak = rng.uniform(.72f, 1.f);
    const float wave = .87f + .13f * std::sin(.21f * along + rng.uniform(0.f, 6.f));
    const float amount = peak * wave * band(start + 9.f, end - 7.f, 10.f);
    sky.z = glm::mix(std::max(gloom,.16f*wet), .77f + .19f * peak, band(start, end, 27.f));
    if (winter && front % 3 != 1) sky.w = amount;
    else sky.y = amount;
    return sky;
}

struct Current {
    glm::vec4 sky{};
    float sunshine = 0.f, breaks = 0.f;
    bool initialized = false;

    void update(dayclock::Light& light, glm::vec4 target, float dt, float altitude, bool indoors, bool cabin,
                Mode mode = Mode::Auto) {
        advance(target,dt,mode);
        apply(light,altitude,indoors,cabin);
    }

    void advance(glm::vec4 target,float dt,Mode mode) {
        const float blend = initialized ? 1.f - std::exp(-std::clamp(dt, 0.f, .2f) * 1.65f) : 1.f;
        initialized = true;
        sky = glm::mix(sky, target, blend);
        const float sun = mode == Mode::Sunshine ? 1.f : 0.f;
        sunshine = glm::mix(sunshine, sun, blend);
        if (std::abs(sunshine - sun) < .0005f) sunshine = sun;
        const float gap = mode == Mode::Scattered ? 1.f : 0.f;
        breaks = glm::mix(breaks, gap, blend);
        if (std::abs(breaks - gap) < .0005f) breaks = gap;
        for (int i = 0; i < 4; ++i)
            if (std::abs(sky[i] - target[i]) < .0005f) sky[i] = target[i];
    }

    void apply(dayclock::Light& light,float altitude,bool indoors,bool cabin) const {
        light.sunshine=sunshine;
        light.cloudBreaks=breaks;
        light.weather = sky;
        light.clearSun *= 1.f - sky.z;
        light.precipitationNear = cabin ? 3.5f : .85f;
        light.precipitationDensity = indoors ? 0.f : 1.f - glm::smoothstep(1850.f, 3000.f, altitude);
    }
};

inline float audibility(const dayclock::Light& light) {
    return light.precipitationDensity * (light.precipitationNear > 1.f ? .4f : 1.f);
}

}
