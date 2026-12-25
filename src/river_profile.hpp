#pragma once

#include "noise.hpp"
#include "watershed.hpp"

namespace terrain {

// Chainage is measured along the rounded bed, including the bends. The
// width budget is proportional to distance, independent of drainage-grid size.
inline void shapeChannel(std::vector<RiverPoint>& points, std::uint64_t salt) {
    double upstream = 0.;
    const double mouth = points.back().halfWidth;
    const double growth = mouth >= 60. ? .000006 : .000012;
    for (std::size_t k = points.size() - 1; k-- > 0;) {
        const double segment = glm::distance(points[k].position, points[k+1].position);
        upstream += segment;
        const double pinch = noise::gradient(salt, {upstream / 3400., .45});
        const double target = mouth * std::exp(-growth * upstream) *
                              (1. + .075 * pinch * glm::smoothstep(0., 2800., upstream));
        const double limit = segment * .000023;
        points[k].halfWidth = std::clamp(target, points[k+1].halfWidth * (1.-limit),
                                               points[k+1].halfWidth * (1.+limit));
    }
}

// Long sweeps, short bends and nearly straight runs without a fixed period.
inline double channelBend(std::uint64_t salt, double arc) {
    const double reach = 710. + 270. * noise::gradient(salt, {arc / 3800., .12});
    const double drift = 175. * noise::gradient(salt + 1, {arc / 1470., .36});
    return 1.65 * noise::gradient(salt + 2, {(arc + drift) / 750., .73})
           + .44 * noise::gradient(salt + 3, {(arc + drift) / 337., .28}) * reach / 710.;
}

} // namespace terrain
