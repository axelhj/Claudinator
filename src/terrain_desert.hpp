#pragma once

#include "noise.hpp"
#include "rng.hpp"

#include <glm/glm.hpp>

#include <cmath>

namespace terrain::desert {

// A gradual windward ramp, then a short, steep lee face. Rounded crests
// avoid the pinched triangles and hard ride of a literal sawtooth wave.
inline double slipFace(double phase) {
    const double cycle=phase-std::floor(phase);
    const double u=cycle<.73 ? cycle/.73 : (1.-cycle)/.27;
    return u*u*(2.-u)+.14*u*u*(1.-u);
}

// Broad moving dunes broken by crescent ridges and bare hardpan. The
// clearance mask is established after the major infrastructure has been
// sited. This keeps the original ground on roads, rail, runways and lots.
inline double relief(std::uint64_t seed,glm::dvec2 p,double shore,double height,double mask) {
    if (mask<=0. || shore<5. || height>=920.) return 0.;
    const auto salt=rng::hash(seed,0xDE57);
    const glm::dvec2 q{.8*p.x+.6*p.y,.8*p.y-.6*p.x};
    const double fetch=glm::smoothstep(-.4,.33,noise::gradient(salt,p/4100.));
    const double wind=noise::gradient(salt+1,q/glm::dvec2(1710.,1090.));
    const double bend=noise::gradient(salt+2,q/glm::dvec2(610.,318.));
    const double phase=(q.x+174.*wind+48.*bend)/288.;
    const double crescent=noise::gradient(salt+3,q/glm::dvec2(348.,150.));
    const double crest=slipFace(phase);
    const double spur=slipFace(2.07*phase+.20*crescent+.00024*q.y);
    const double sand=crest*(23.+10.*wind+5.*bend)+spur*(3.8+1.6*crescent);
    const double amount=.23+.77*fetch;
    const double coast=glm::smoothstep(5.,235.,shore);
    return mask*coast*(1.-glm::smoothstep(350.,920.,height))*amount*sand;
}

inline glm::dvec3 mapTint(double height,double slope) {
    const double rock=glm::max(glm::smoothstep(130.,860.,height),glm::smoothstep(.19,.62,slope));
    return glm::mix(glm::dvec3(.94,.77,.48),glm::dvec3(.56,.36,.25),rock);
}

}
