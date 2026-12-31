#pragma once

#include "gen/garden.hpp"

namespace gen::parcel {
inline constexpr float kSidePassage=2.38f;
inline constexpr float kGateInset=1.42f;

inline float alleyWidth(town::Outline outline) {
    if (outline.winding()) {
        constexpr float width[]{2.42f,2.12f,2.64f,1.54f,2.02f,1.06f,2.26f};
        return width[outline.tilt-7];
    }
    return outline.tilt<16 ? 3.2f+.07f*outline.tilt : 5.2f+.033f*(outline.tilt-16);
}

inline town::ParcelRing<float> pavingRing(const Placement& p) {
    if (const auto court=garden::plan(p)) {
        const auto w=court.paving(p);
        return town::Outline{}.ring(glm::vec2{court.left,w.start.y},glm::vec2{court.right,w.gate.y+w.verge});
    }
    if (!p.outline.angular() || p.outline.shape==town::Profile::RearWing) return {};
    if (p.outline.shape!=town::Profile::StreetWing) return p.outline.ring(p.lot.min,p.lot.max);
    const auto half=p.lot.max+glm::vec2(kSidePassage,0);
    return town::Outline{town::Profile::Court,p.outline.tilt}.ring(-half,half);
}
}
