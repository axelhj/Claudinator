#pragma once

#include "gen/pass_approach.hpp"

#include <algorithm>
#include <limits>

namespace gen::roadparts {

struct JunctionGrade {
    const town::Road* road;
    std::size_t first, end;
    double firstArc, arc, overlap;
    std::optional<PassApproach> pass{};
    static constexpr double blend = 28.0;

    double weight(double s) const {
        const double t = std::clamp((std::abs(s - arc) - overlap) / blend, 0.0, 1.0);
        return 1.0 - t * t * (3.0 - 2.0 * t);
    }

    double height(glm::dvec2 p, double step) const {
        if (pass) return pass->height(p);
        double arcAt = firstArc, distance = std::numeric_limits<double>::infinity(), y = 0.0;
        for (std::size_t i = first; i < end; ++i) {
            const glm::dvec2 start = road->pts[i], along = road->pts[i + 1] - start;
            const double len = glm::length(along);
            if (len <= 1e-9) continue;
            const double t = std::clamp(glm::dot(p - start, along) / len, 0.0, len);
            const glm::dvec2 delta = p - (start + along * (t / len));
            const double d = glm::dot(delta, delta);
            if (d < distance) {
                distance = d;

                const double a = std::floor(t / step) * step, b = std::min(a + step, len);
                const double f = b > a ? (t - a) / (b - a) : 0.0;
                y = glm::mix(road->gradeAt(arcAt + a), road->gradeAt(arcAt + b), f);
            }
            arcAt += len;
        }

        return y + liftOf(road->kind) + town::kLayerLift * road->layer - 0.008;
    }
};

inline std::vector<JunctionGrade> junctionGrades(const Ctx& c, const Near& near, const town::Road& road) {
    std::vector<JunctionGrade> joins;
    for (const auto& a:passApproaches(c,near,road))
        joins.push_back({nullptr,0,0,0.,a.arc,a.overlap,a});
    if (!road.grade || road.sidewalk > 0.0 || town::mountainRoad(road)) return joins;
    constexpr double search = 96.0;
    const glm::dvec2 lo = c.origin - search, hi = c.origin + grid::kCellSize + search;
    double arc = 0.0;
    for (std::size_t i = 0; i < road.pts.size(); ++i) {
        const glm::dvec2 p = road.pts[i];
        if (i > 0) arc += glm::length(p - road.pts[i - 1]);
        if (p.x < lo.x || p.y < lo.y || p.x > hi.x || p.y > hi.y) continue;
        const glm::dvec2 branch = road.pts[std::min(i + 1, road.pts.size() - 1)] - road.pts[i > 0 ? i - 1 : 0];
        const double len = glm::length(branch);
        if (len <= 1e-9) continue;
        const town::Road* through = nullptr;
        std::size_t vertex = 0;
        double overlap = 0.0;
        for (const town::Road* other : near.roads) {
            if (!other->grade || other->pts.size() < 3 || other->width <= (through ? through->width : road.width)) continue;
            const auto node = std::find(other->pts.begin() + 1, other->pts.end() - 1, p);
            if (node == other->pts.end() - 1) continue;
            const glm::dvec2 axis = node[1] - node[-1];
            const double axisLen = glm::length(axis);
            if (axisLen <= 1e-9) continue;
            const double sine = std::abs(axis.x * branch.y - axis.y * branch.x) / (axisLen * len);
            // A slip approaches tangentially and can overlap the first few
            // metres of a graded bridge approach. Follow its carriageway
            // across the entire merge so the tyre does not hit a step.
            if (sine < (road.slip ? .17 : .35)) continue;
            const double cosAngle = std::abs(glm::dot(axis, branch)) / (axisLen * len);
            const double mouth = (other->width + road.width * cosAngle) * 0.5 / sine + 2.0;
            const double reach = mouth + JunctionGrade::blend;
            if (near.deckOf(&road, arc - reach, arc + reach)) continue;
            const double otherArc = town::arcLength(*other, p);
            if (!road.slip && near.deckOf(other, otherArc - reach - road.width, otherArc + reach + road.width)) continue;
            through = other;
            vertex = std::size_t(node - other->pts.begin());
            overlap = mouth;
        }
        if (!through) continue;

        const auto& points = through->pts;
        std::size_t first = vertex, end = vertex;
        double preceding = 0.0, following = 0.0;
        const double reach = overlap + JunctionGrade::blend + road.width;
        for (; first > 0 && preceding < reach; --first) preceding += glm::length(points[first] - points[first - 1]);
        for (; end + 1 < points.size() && following < reach; ++end) following += glm::length(points[end + 1] - points[end]);
        double firstArc = 0.0;
        for (std::size_t j = 0; j < first; ++j) firstArc += glm::length(points[j + 1] - points[j]);
        joins.push_back({through, first, end, firstArc, arc, overlap});
    }
    return joins;
}

inline double junctionHeight(const std::vector<JunctionGrade>& joins, double s, glm::dvec2 p,
                             double base, const Ctx& c,double extra) {
    double sum = 0.0, total = 0.0, strongest = 0.0;
    for (const JunctionGrade& join : joins) {
        const double w = join.weight(s);
        if (w == 0.0) continue;
        sum += w * (join.height(p, c.step())+(join.pass ? 0. : extra));
        total += w;
        strongest = std::max(strongest, w);
    }
    return total > 0.0 ? glm::mix(base, sum / total, strongest) : base;
}

}
