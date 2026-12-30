#pragma once

#include "gen/placement.hpp"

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

// Recover the full paved lot, including the side passages and the gap
// between wings. Both wings are emitted together at the same origin.
// The street wing has the street's orientation and original front edge.
inline town::ParcelRing<float> pavingRing(const Placement& p) {
    if (!p.outline.angular() || p.outline.shape==town::Profile::RearWing) return {};
    if (p.outline.shape!=town::Profile::StreetWing) return p.outline.ring(p.lot.min,p.lot.max);
    const auto half=p.lot.max+glm::vec2(kSidePassage,0);
    return town::Outline{town::Profile::Court,p.outline.tilt}.ring(-half,half);
}
} // namespace gen::parcel
