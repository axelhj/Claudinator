#pragma once

#include "roads.hpp"

#include <algorithm>
#include <cmath>

namespace town {

// Only straight, two-arm continuations can lose a lane here. Junctions,
// slip roads and divided avenues keep their own mouths and markings.
inline bool motorwayMerge(const Road& highway,const Road& street,double alignment) {
    return highway.kind==RoadKind::Highway && !highway.slip && highway.width==kHighwayWidth &&
           highway.sidewalk==0. && street.kind==RoadKind::Arterial && !street.slip && !street.dirt &&
           street.width>=6. && street.halfCorridor()<highway.width*.5 && alignment>.94;
}
inline constexpr double kMergeRun=112.;
inline double mergeWeight(double distance,double run) {
    return 1.-glm::smoothstep(0.,run,distance);
}


// An airport road cutting across the last few metres of a highway can
// cross its feeder too. Use the existing junction instead of three pins
// inside one patch of pavement. Keep both ends of the airport route.
template<class Clear>
void alignMotorwayJunction(const Road& road, std::vector<glm::dvec2>& path, const Clear& clear) {
    if (road.kind != RoadKind::Highway || road.pts.size() < 2) return;
    const double reach = road.width * .5;
    for (bool start : {true, false}) {
        const auto node = start ? road.pts.front() : road.pts.back();
        const auto next = start ? road.pts[1] : road.pts[road.pts.size() - 2];
        for (std::size_t k = 1; k < path.size(); ++k) {
            const auto a = path[k - 1], b = path[k];
            const auto x = segmentCross(node, next, a, b);
            if (!x || x->x * glm::distance(node, next) > reach) continue;
            if (std::min(glm::distance(node, a), glm::distance(node, b)) < 3. * reach) continue;
            if (clear(a, node, b)) path.insert(path.begin() + std::ptrdiff_t(k), node);
            break;
        }
    }
}

// Keep the full lateral width even when a short approach cannot fit a
// mitre. The two clipped sections leave a sector for the outside bend.
inline double clippedMitre(double turn, double width, double length) {
    const double limit = std::min(1., .9 * length / width);
    return std::clamp(std::tan(.5 * turn), -limit, limit);
}

inline glm::dvec2 motorwaySection(const Road& r, std::size_t i, glm::dvec2* bankLimit = nullptr,
                                  bool leaving = false) {
    // Joining roads insert pins on either side of a bend, sometimes just
    // centimetres apart. Carry a common cross-section across links too short
    // to fit the mitre, instead of scaling four lanes down to the link size.
    const auto& pts = r.pts;
    const auto shortLink = [&](std::size_t j) {
        const auto d = pts[j + 1] - pts[j];
        const double len = glm::length(d);
        if (len < 1e-9) return true;
        if (j == 0 || j + 2 >= pts.size()) return false;
        const auto a = pts[j] - pts[j - 1], b = pts[j + 2] - pts[j + 1];
        const double la = glm::length(a), lb = glm::length(b);
        const auto u = d / len;
        const double enter = la > 1e-9 ? glm::dot(a / la, u) : 1.;
        const double leave = lb > 1e-9 ? glm::dot(b / lb, u) : 1.;
        // halfWidth * tan(turn / 2) > 0.45 * len, without taking acos.
        const double cosine = std::min(enter, leave);
        return r.width * r.width * (1. - cosine) > .81 * len * len * (1. + cosine);
    };
    std::size_t first = i, last = i;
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
    auto lo = in, hi = out;
    if (first < last) {
        const auto angle = [&](glm::dvec2 d) { return std::atan2(glm::dot(left(in), d), glm::dot(in, d)); };
        if (angle(out) < 0.) std::swap(lo, hi);
        for (auto k = first; k < last; ++k) {
            const auto v = pts[k + 1] - pts[k];
            const double len = glm::length(v);
            if (len <= 1e-9) continue;
            if (angle(v) < angle(lo)) lo = v / len;
            if (angle(v) > angle(hi)) hi = v / len;
        }
    }
    const auto clipped = [&] {
        const auto v = pts[i] - pts[i - 1], w = pts[i + 1] - pts[i];
        const double dl = glm::length(v), dr = glm::length(w);
        if (std::min(dl, dr) <= 1e-9) return left(in);
        const double turn = std::atan2(glm::dot(left(v), w), glm::dot(v, w));
        const double reach = clippedMitre(turn, r.width, std::min(dl, dr));
        if (bankLimit && std::abs(reach) > 1e-8)
            (*bankLimit)[turn > 0. ? 1 : 0] = std::max(0., .45 * std::min(dl, dr) / std::abs(reach) - .5 * r.width);
        return leaving ? (left(w) + reach * w) / dr : (left(v) - reach * v) / dl;
    };
    const double sum = glm::length(lo + hi);
    if (sum < 1e-8) return clipped();
    const auto side = left(lo + hi) / sum;
    const double width = .5 * r.width, scale = 2. / sum;
    const double before = -glm::dot(side, in), after = glm::dot(side, out);
    if (scale * width * std::abs(before) > .45 * a || scale * width * std::abs(after) > .45 * b)
        return clipped();
    if (bankLimit) {
        for (const auto& [length, offset] : {std::pair{a, before}, std::pair{b, after}}) {
            if (std::abs(offset) < 1e-9) continue;
            auto& limit = (*bankLimit)[offset > 0. ? 1 : 0];
            limit = std::min(limit, .45 * length / (scale * std::abs(offset)) - width);
        }
    }
    return side * scale;
}

inline glm::dvec2 motorwayBanks(const Road& r, std::size_t i, glm::dvec2& limits, bool leaving = false) {
    const auto side = motorwaySection(r, i, &limits, leaving);
    for (auto k : {i ? i - 1 : i, std::min(i + 1, r.pts.size() - 1)}) {
        if (k == i) continue;
        glm::dvec2 neighbour(1e9);
        motorwaySection(r, k, &neighbour);
        limits = glm::min(limits, neighbour + .12 * glm::distance(r.pts[k], r.pts[i]));
    }
    return side;
}

inline void limitMotorwayGrade(const Road& r, const std::vector<double>& at, double maxDrop,
                               std::vector<double>& drop) {
    for (std::size_t i = 1; i < at.size(); ++i) {
        const double len = at[i] - at[i - 1];
        if (len < 1e-9) continue;
        const auto before = motorwaySection(r, i - 1, nullptr, true), after = motorwaySection(r, i);
        const auto dir = (r.pts[i] - r.pts[i - 1]) / len;
        const double loss = .5 * r.width * std::abs(glm::dot(after - before, dir)) / len;
        if (loss < 1e-6) continue;
        const auto first = std::size_t(at[i - 1] / kGradeStep);
        const auto last = std::size_t(std::ceil(at[i] / kGradeStep));
        for (auto k = first; k < last && k < drop.size(); ++k)
            drop[k] = std::min(drop[k], maxDrop * std::max(.1, 1. - loss));
    }
}

}
