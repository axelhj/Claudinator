#pragma once

#include "noise.hpp"
#include "terrain.hpp"
#include "watershed.hpp"

namespace terrain {

inline glm::dvec2 joinedBank(glm::dvec2 incoming, glm::dvec2 outgoing, double width) {
    const auto normal = glm::normalize(glm::dvec2(-incoming.y, incoming.x));
    const auto next = glm::normalize(glm::dvec2(-outgoing.y, outgoing.x));
    const auto sum = normal + next;
    const auto bisector = glm::dot(sum, sum) > 0.001 ? glm::normalize(sum) : normal;
    return bisector * (width / std::max(0.65, glm::dot(normal, bisector)));
}

// A bend may cross a low saddle between drainage nodes. Bound the water
// by the lower bank, including the mitre, then propagate cuts downstream.
// A reverse pass starts steep descents early without ever raising the bed.
inline bool fitWaterLevels(std::vector<RiverPoint>& points, const Island& land) {
    const auto last = points.size() - 1;
    const double outlet = points.back().surface;
    std::vector<double> distance(last + 1);
    std::vector<glm::dvec2> banks(last + 1);
    for (std::size_t i = 0; i <= last; ++i) {
        const auto before = points[i ? i - 1 : i].position;
        const auto after = points[i < last ? i + 1 : i].position;
        const auto p = points[i].position;
        banks[i] = joinedBank(i ? p - before : after - p, i < last ? after - p : p - before, points[i].halfWidth);
        if (i) distance[i] = distance[i - 1] + glm::distance(p, before);
    }
    for (std::size_t i = 0; i < last; ++i) {
        const auto p = points[i].position;
        const auto delta = points[i + 1].position - p;
        double ceiling = land.height(p);
        const double centre = ceiling;
        for (double t : {0., .5}) {
            const auto offset = glm::mix(banks[i], banks[i+1], t);
            for (double side : {-1.05, 0., 1.05})
                ceiling = std::min(ceiling, land.height(p + delta*t + offset*side));
        }
        // Only spend extra samples on broad, steep or rapidly changing sections.
        if (centre - ceiling > 1. || points[i].halfWidth > 35.) {
            for (double t : {0., .25, .5, .75}) {
                const auto edge = glm::mix(banks[i],banks[i+1],t);
                for (double k : {-1., -.75, -.5, -.25, 0., .25, .5, .75, 1.})
                    ceiling = std::min(ceiling, land.height(p + delta*t + edge*k));
            }
        }
        // Reject a hanging tributary when its receiving channel is above its valley.
        if (outlet > 0. && ceiling < outlet) return false;
        const double floor = outlet + .000008 * (distance.back() - distance[i]);
        double level = std::max(floor, ceiling - .85);
        if (i) level = std::max(floor, std::min(level, points[i-1].surface - .00015*(distance[i]-distance[i-1])));
        // Try the next drainage route instead of trenching through a ridge.
        if (centre - level > 72.) return false;
        points[i].surface = level;
    }
    for (std::size_t i = last; i-- > 0;) {
        const double limit = points[i+1].surface + .065*(distance[i+1]-distance[i]);
        if (points[i].surface <= limit) continue;
        if (land.height(points[i].position) - limit > 72.) return false;
        points[i].surface = limit;
    }
    for (std::size_t i = 0; i < last; ++i)
        for (double t : {.25, .5, .75})
            if (land.height(glm::mix(points[i].position, points[i+1].position, t)) -
                glm::mix(points[i].surface, points[i+1].surface, t) > 72.) return false;
    return true;
}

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
