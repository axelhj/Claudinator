#pragma once

#include <glm/glm.hpp>

#include <array>
#include <numbers>

#include <algorithm>
#include <cmath>

namespace dayclock {

inline constexpr double kDay = 750.0, kNight = 150.0, kFade = 30.0;
inline constexpr double kCycle = kDay + kNight;

inline double morning(double seconds) {
    return (std::floor(seconds / kCycle) + 1.0) * kCycle;
}

inline bool isNight(double seconds) {
    return seconds - (morning(seconds) - kCycle) >= kDay;
}

inline double toggleDayNight(double seconds) {
    // Jump past dusk so the first press visibly changes the light.
    return isNight(seconds) ? morning(seconds) : morning(seconds) - kNight + kFade;
}

inline double advance(double seconds, double dt) {
    return seconds + std::max(0.0, dt);
}
inline constexpr float kNightLight = .08f;
inline const glm::vec3 kNoon=glm::normalize(glm::vec3(.45f,.8f,.3f));
inline const glm::vec3 kWest=glm::normalize(glm::vec3(.3f,0.f,-.45f));

struct Light {
    float light=1.f,night=0.f,glow=0.f,clearSun=0.f;
    glm::vec4 weather{}; // Snow cover, rainfall, overcast, snowfall.
    float precipitationNear=.85f,precipitationDensity=1.f,sunshine=0.f,cloudBreaks=0.f;
    float angle=0.f,skyglow=0.f,direct=1.f,starAngle=0.f;
    glm::vec3 sun=kNoon,moon=-kNoon,key=kNoon;

    std::array<float,24> uniforms() const {
        return {light,night,glow,clearSun,weather.x,weather.y,weather.z,weather.w,
                sunshine,starAngle,skyglow,cloudBreaks,key.x,key.y,key.z,direct,
                sun.x,sun.y,sun.z,0.f,moon.x,moon.y,moon.z,0.f};
    }
};

inline Light at(double seconds) {
    constexpr double pi=std::numbers::pi;
    const double u=seconds-kCycle*std::floor(seconds/kCycle);
    const double dusk=glm::smoothstep(kDay,kDay+kFade,u);
    const double dawn=glm::smoothstep(kCycle-kFade,kCycle,u);
    Light l;
    l.night=float(dusk*(1.-dawn));
    l.light=glm::mix(1.f,kNightLight,l.night);
    l.glow=std::min(l.night*1.6f,1.f);

    // Advance the apparent sky about a fixed polar axis. Ease into the
    // faster night arc with equal angular velocity at either day boundary.
    constexpr double edge=1.27, rate=2.*edge/kDay;
    const double t=glm::clamp((u-kDay)/kNight,0.,1.);
    const double angle=rate*u-edge+(2.*pi-rate*kCycle)*t*t*(3.-2.*t);
    l.angle=float(angle);
    // Keep the solar and lunar ephemerides on the short day. Accumulate
    // a tenth turn of the stars per day, including across day boundaries.
    const double day=std::fmod(std::floor(seconds/kCycle),10.);
    l.starAngle=float((angle+2.*pi*day)*.1);
    const auto body=[](double a) { return kNoon*float(std::cos(a))+kWest*float(std::sin(a)); };
    l.sun=body(angle);
    // Keep an illuminated moon in each short night, with a slight drift
    // against the stars and an orbital tilt over successive days.
    const double drift=2.*pi*seconds/(27.*kCycle);
    l.moon=glm::normalize(body(angle+pi+.14*std::sin(drift))+
                          glm::cross(kNoon,kWest)*float(.095*std::cos(drift)));
    const bool lunar=l.sun.y<0.f;
    auto source=lunar ? l.moon : l.sun;
    l.direct=(lunar ? .40f : 1.f)*glm::smoothstep(0.f,.26f,source.y);
    // Keep shadow frusta and the analytic sky well conditioned at the
    // horizon. The visible discs always use their true elevation.
    source.y=std::max(.115f,source.y);
    l.key=glm::normalize(source);
    return l;
}

}
