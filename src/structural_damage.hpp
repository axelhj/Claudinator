#pragma once

#include <algorithm>
#include <cmath>

namespace fire {

// Effective energy absorbed by the structure, in gameplay joules. These
// are balance values independent of blast radius and visual effects.
inline constexpr float kMissileJ=4'000'000.f;
inline constexpr float kAircraftBombJ=3.f*kMissileJ;
inline constexpr double kRoofBurnSeconds=7200.;

struct StructuralDamage {
    float capacityJ=0.f;
    float impactJ=0.f;
    float heatJ=0.f;

    static float capacity(float area,int floors,bool home) {
        const float levels=float(std::max(0,floors-1));
        if (home) {
            // Fixed shell, floor area and upper storeys. Small homes span
            // 28–72 MJ. Round to whole kJ for exact repeated impacts.
            const float kj=20000.f+125.f*area+6000.f*levels;
            return std::clamp(std::round(kj),28000.f,72000.f)*1000.f;
        }
        return 500000.f*std::sqrt(std::max(16.f,area))*(1.f+.25f*levels);
    }

    float sustainedJ() const { return impactJ+heatJ; }
    float roofJ() const { return capacityJ/6.f; }
    bool roofGone() const { return capacityJ>0 && sustainedJ()>=roofJ(); }
    bool wallsGone() const { return capacityJ>0 && impactJ>=.55f*capacityJ; }
    bool levelled() const { return capacityJ>0 && impactJ>=capacityJ; }

    void hit(float joules) { impactJ=std::min(capacityJ,impactJ+std::max(0.f,joules)); }

    // Only the longest sustained burn counts. Several nearby fire sources
    // must not multiply the heating rate. Fire alone can cost the roof.
    void burn(double age) {
        heatJ=std::max(heatJ,roofJ()*float(std::clamp(age/kRoofBurnSeconds,0.,1.)));
    }

    void retain(const StructuralDamage& previous) {
        if (previous.capacityJ<=0) return;
        // A 1 J capacity represents an old save's normalized blast fraction.
        if (capacityJ<=1) capacityJ=previous.capacityJ;
        const float scale=previous.capacityJ==1 ? capacityJ : 1.f;
        impactJ=std::max(impactJ,previous.impactJ*scale);
        heatJ=std::max(heatJ,previous.heatJ*scale);
    }
};
}
