#pragma once

#include "roads.hpp"

#include <algorithm>
#include <cmath>

namespace town {

// Both adjoining strips must use exactly the same section at a bend,
// including when a cell boundary separates the two mesh builders.
inline glm::dvec2 motorwaySection(const Road& r, std::size_t i, glm::dvec2* bankLimit = nullptr) {
    // A crossing can insert a collinear pin within metres of an existing
    // vertex. Keep both centres and carry one section across the short link.
    const auto& pts = r.pts;
    std::size_t first = i, last = i;
    const auto shortLink = [&](std::size_t j) {
        const auto d = pts[j + 1] - pts[j];
        const double len = glm::length(d);
        if (len < 1e-9) return true;
        if (len >= 5. || j == 0 || j + 2 >= pts.size()) return false;
        const auto a = pts[j] - pts[j - 1], b = pts[j + 2] - pts[j + 1];
        const double la = glm::length(a), lb = glm::length(b);
        return std::min(la, lb) >= 5. && glm::dot(a / la, b / lb) > .9 &&
               std::max(glm::dot(a / la, d / len), glm::dot(b / lb, d / len)) > .9999;
    };
    while (first && shortLink(first - 1)) --first;
    while (last + 1 < pts.size() && shortLink(last)) ++last;
    const auto prev = first ? pts[first] - pts[first - 1] : glm::dvec2(0.);
    const auto next = last + 1 < pts.size() ? pts[last + 1] - pts[last] : glm::dvec2(0.);
    const auto left = [](glm::dvec2 d) { return glm::dvec2(-d.y, d.x); };
    const double a = glm::length(prev), b = glm::length(next);
    if (a < 1e-9 && b < 1e-9) return {0., 0.};
    if (a < 1e-9) return left(next / b);
    if (b < 1e-9) return left(prev / a);
    const auto in = prev / a, out = next / b;
    const double sum = glm::length(in + out);
    if (sum < 1e-8) return left(in);
    const auto side = left(in + out) / sum;
    // At a constrained connector each end may consume at most 45% of
    // the chord. On circular arcs the full perpendicular width fits.
    const double reach = std::max(1e-9, std::abs(glm::dot(side, in)));
    const double width = .5 * r.width;
    const double scale = std::min(2. / sum, .45 * std::min(a, b) / (reach * width));
    // Keep the foot of the embankment short of the centre of curvature too.
    if (bankLimit) {
        const int inside = glm::dot(side, in) < 0. ? 1 : 0;
        (*bankLimit)[inside] = std::max(0., .45 * std::min(a, b) / (reach * scale) - width);
    }
    return side * scale;
}

// Taper into the capped bank over the neighbouring chords. A sudden change
// of width at a tangent creates one near-vertical triangle on the hillside.
inline glm::dvec2 motorwayBanks(const Road& r, std::size_t i, glm::dvec2& limits) {
    const auto side = motorwaySection(r, i, &limits);
    for (auto k : {i ? i - 1 : i, std::min(i + 1, r.pts.size() - 1)}) {
        if (k == i) continue;
        glm::dvec2 neighbour(1e9);
        motorwaySection(r, k, &neighbour);
        limits = glm::min(limits, neighbour + .12 * glm::distance(r.pts[k], r.pts[i]));
    }
    return side;
}

// The inside shoulder travels less distance for the same elevation gain.
// Limit the grade over its projected run, including partial sample steps.
inline void limitMotorwayGrade(const Road& r, const std::vector<double>& at, double maxDrop,
                               std::vector<double>& drop) {
    auto before = motorwaySection(r, 0);
    for (std::size_t i = 1; i < at.size(); ++i) {
        const double len = at[i] - at[i - 1];
        if (len < 1e-9) continue;
        const auto after = motorwaySection(r, i);
        const auto dir = (r.pts[i] - r.pts[i - 1]) / len;
        const double loss = .5 * r.width * std::abs(glm::dot(after - before, dir)) / len;
        before = after;
        if (loss < 1e-6) continue;
        const auto first = std::size_t(at[i - 1] / kGradeStep);
        const auto last = std::size_t(std::ceil(at[i] / kGradeStep));
        for (auto k = first; k < last && k < drop.size(); ++k)
            drop[k] = std::min(drop[k], maxDrop * std::max(.1, 1. - loss));
    }
}

}
