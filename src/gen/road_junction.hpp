#pragma once

#include "gen/road_parts.hpp"

#include <algorithm>
#include <limits>

namespace gen::roadparts {

struct JunctionGrade {
    const town::Road* road;
    std::size_t first, end;
    double firstArc, arc, overlap;
    static constexpr double blend = 28.0;

    double weight(double s) const {
        const double t = std::clamp((std::abs(s - arc) - overlap) / blend, 0.0, 1.0);
        return 1.0 - t * t * (3.0 - 2.0 * t);
    }

    double height(glm::dvec2 p, double step) const {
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
                // Follow the triangles of the through road, including between its grade samples.
                const double a = std::floor(t / step) * step, b = std::min(a + step, len);
                const double f = b > a ? (t - a) / (b - a) : 0.0;
                y = glm::mix(road->gradeAt(arcAt + a), road->gradeAt(arcAt + b), f);
            }
            arcAt += len;
        }
        // Keep overlapping asphalt surfaces separated, below the through road.
        return y + liftOf(road->kind) + town::kLayerLift * road->layer - 0.008;
    }
};

inline std::vector<JunctionGrade> junctionGrades(const Ctx& c, const Near& near, const town::Road& road,
                                                 const town::Viaduct* deck) {
    std::vector<JunctionGrade> joins;
    if (!road.grade || road.sidewalk > 0.0) return joins;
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
            if (sine < 0.35) continue;
            const double cosAngle = std::abs(glm::dot(axis, branch)) / (axisLen * len);
            const double mouth = (other->width + road.width * cosAngle) * 0.5 / sine + 2.0;
            const double reach = mouth + JunctionGrade::blend;
            if (deck && arc + reach > deck->s0 && arc - reach < deck->s1) continue;
            if (const auto* crossing = near.deckOf(other)) {
                const double otherArc = town::arcLength(*other, p);
                if (otherArc + reach + road.width > crossing->s0 && otherArc - reach - road.width < crossing->s1) continue;
            }
            through = other;
            vertex = std::size_t(node - other->pts.begin());
            overlap = mouth;
        }
        if (!through) continue;
        // Project onto the real polyline on both sides of the node, including short segments.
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
                             double base, const Ctx& c) {
    double sum = 0.0, total = 0.0, strongest = 0.0;
    for (const JunctionGrade& join : joins) {
        const double w = join.weight(s);
        if (w == 0.0) continue;
        sum += w * join.height(p, c.step());
        total += w;
        strongest = std::max(strongest, w);
    }
    return total > 0.0 ? glm::mix(base, sum / total, strongest) : base;
}

inline double stripHeight(const Ctx& c, const town::Road* graded, const town::Viaduct* deck,
                          const std::vector<JunctionGrade>* joins, double s, glm::dvec2 p, double lift) {
    const double g = graded ? graded->gradeAt(s) : roadHeight(c.island, p);
    const double base = (deck ? deck->top(s, g) : g) + lift;
    return (joins ? junctionHeight(*joins, s, p, base, c) : base) + c.lodLift();
}

inline std::vector<double> pavementOffsets(const town::Road& r) {
    const double half = r.width * 0.5;
    return r.kind == RoadKind::Highway ? std::vector<double>{-half, -1.5, 1.5, half}
                                       : std::vector<double>{-half, 0.0, half};
}

template<class Blocked, class Emit>
void splitRoadEdge(double start, double end, Blocked blocked, Emit emit) {
    const double middle = (start + end) * 0.5;
    const bool first = blocked(start), mid = blocked(middle), last = blocked(end);
    if (first == mid && mid == last) {
        emit(start, end, mid);
        return;
    }
    const auto boundary = [&](double a, double b, bool state) {
        for (int i = 0; i < 7; ++i) {
            const double probe = (a + b) * 0.5;
            if (blocked(probe) == state) a = probe;
            else b = probe;
        }
        return (a + b) * 0.5;
    };
    double from = start;
    if (first != mid) {
        const double cut = boundary(start, middle, first);
        emit(from, cut, first);
        from = cut;
    }
    if (mid != last) {
        const double cut = boundary(middle, end, mid);
        emit(from, cut, mid);
        from = cut;
    }
    emit(from, end, last);
}

inline void roadEdge(Ctx& c, glm::dvec2 a, glm::dvec2 b, double ya, double yb,
                     glm::vec3 outward, bool bank, bool walk, bool mouth, bool graded,
                     bool closeA, bool closeB) {
    c.m.surface = walk ? kKerb : mouth ? kAsphalt : kRoadEdge;
    const double lowA = std::min(ya - kSkirtDepth, c.island.ground(a) - 0.22);
    const double lowB = std::min(yb - kSkirtDepth, c.island.ground(b) - 0.22);
    c.quad(c.local(a, lowA), c.local(b, lowB), c.local(b, yb), c.local(a, ya),
           {0, 0}, {1, 0}, {1, 1}, {0, 1}, outward);
    if (!bank || mouth) return;
    const auto foot = [&](glm::dvec2 p, double y) {
        const double drop = graded ? std::max(0.0, y - c.island.ground(p)) : 0.0;
        return p + glm::dvec2(outward.x, outward.z) * (kBank + 1.6 * drop);
    };
    const auto qa = foot(a, ya), qb = foot(b, yb);
    const auto paved = [&](glm::dvec2 p) { return c.city ? c.city->paved(p) : 0.0f; };
    const double sink = 0.08 + c.lodLift();
    const auto footA = c.local(qa, c.island.ground(qa) - sink), footB = c.local(qb, c.island.ground(qb) - sink);
    c.m.surface = kBankSurface;
    c.quad(c.local(a, ya), c.local(b, yb), footB, footA,
           {0, paved(a)}, {0, paved(b)}, {0, paved(qb)}, {0, paved(qa)}, {0, 1, 0});
    // Close the end of the bank when the shoulder stops for intersecting pavement.
    if (closeA) c.m.tri(c.local(a, ya), footA, c.local(a, lowA), {0, paved(a)}, {0, paved(qa)}, {0, paved(a)});
    if (closeB) c.m.tri(c.local(b, yb), c.local(b, lowB), footB, {0, paved(b)}, {0, paved(b)}, {0, paved(qb)});
}

struct TerminalArm {
    const town::Road* road;
    glm::dvec2 along;
    double length, angle;
    bool first;
    double cut = 0.0;

    glm::dvec2 left() const { return {-along.y, along.x}; }
};

struct TerminalJunction {
    glm::dvec2 node;
    std::vector<TerminalArm> arms;
    // Each pair joins an arm's left edge to the next arm's right edge.
    std::vector<std::pair<glm::dvec2, glm::dvec2>> corners;
};

inline bool findTerminalMouths(const Ctx& c, const Near& near, TerminalJunction& junction) {
    auto& arms = junction.arms;
    const auto node = junction.node;
    for (const town::Road* r : near.roads) {
        if (r->pts.size() < 2) continue;
        const auto vertex = std::find(r->pts.begin(), r->pts.end(), node);
        if (vertex == r->pts.end()) continue;
        const bool first = vertex == r->pts.begin();
        if ((!first && vertex != r->pts.end() - 1) || r->dirt || r->deadEnd) return false;
        const glm::dvec2 axis = (first ? vertex[1] : vertex[-1]) - node;
        const double len = glm::length(axis);
        if (len <= kRoadPiece) return false;
        const auto d = axis / len;
        arms.push_back({r, d, len, std::atan2(d.y, d.x), first});
    }
    if (arms.size() < 3) return false;
    std::sort(arms.begin(), arms.end(), [](const auto& a, const auto& b) { return a.angle < b.angle; });
    const auto cross = [](glm::dvec2 a, glm::dvec2 b) { return a.x * b.y - a.y * b.x; };
    for (std::size_t i = 0; i < arms.size(); ++i) {
        auto& a = arms[i];
        auto& b = arms[(i + 1) % arms.size()];
        const auto left = node + a.left() * (a.road->width * 0.5);
        const auto right = node - b.left() * (b.road->width * 0.5);
        double turn = b.angle - a.angle;
        if (i + 1 == arms.size()) turn += 2.0 * kPi;
        if (turn < 0.35) return false;
        if (turn >= kPi) {
            if (!c.owns(left) || !c.owns(right)) return false;
            junction.corners.emplace_back(left, right);
            continue;
        }
        const auto delta = right - left;
        const double sine = cross(a.along, b.along);
        const double ta = cross(delta, b.along) / sine, tb = cross(delta, a.along) / sine;
        if (ta < 0.0 || tb < 0.0) return false;
        a.cut = std::max(a.cut, ta);
        b.cut = std::max(b.cut, tb);
        const auto corner = left + a.along * ta;
        if (!c.owns(corner)) return false;
        junction.corners.emplace_back(corner, corner);
    }
    for (TerminalArm& a : arms) {
        a.cut += 1.0;
        if (a.cut > 24.0 || 2.0 * a.cut >= a.length) return false;
        if (const auto* deck = near.deckOf(a.road)) {
            const double arc = town::arcLength(*a.road, node);
            const double mouth = arc + (a.first ? a.cut : -a.cut);
            if (std::min(arc, mouth) < deck->s1 && std::max(arc, mouth) > deck->s0) return false;
        }
        // Only trim mouths whose strips use the same cell and detail level as the fill.
        for (const double sign : {-1.0, 1.0})
            if (!c.owns(node + a.along * (a.cut + kRoadPiece) + sign * a.left() * a.road->halfCorridor()))
                return false;
    }
    return true;
}

inline std::vector<TerminalJunction> terminalJunctions(const Ctx& c, const Near& near) {
    std::vector<TerminalJunction> junctions;
    for (const town::Road* r : near.roads) {
        if (r->kind != RoadKind::Highway || !r->grade) continue;
        for (const auto node : {r->pts.front(), r->pts.back()}) {
            if (!c.owns(node) || std::any_of(junctions.begin(), junctions.end(), [&](const auto& j) { return j.node == node; }))
                continue;
            TerminalJunction junction{node, {}, {}};
            if (findTerminalMouths(c, near, junction)) junctions.push_back(std::move(junction));
        }
    }
    return junctions;
}

inline glm::dvec2 terminalTrim(const std::vector<TerminalJunction>& junctions, const town::Road* road) {
    glm::dvec2 trim(0.0);
    for (const auto& junction : junctions)
        for (const TerminalArm& a : junction.arms)
            if (a.road == road) trim[a.first ? 0 : 1] = a.cut;
    return trim;
}

inline void addTerminalPavement(Ctx& c, const Near& near, const TerminalJunction& junction) {
    const auto node = junction.node;
    const double level = town::roadHeight(c.island, node) + liftOf(RoadKind::Highway) + c.lodLift();
    std::vector<std::vector<std::pair<glm::dvec2, double>>> mouths;
    for (const TerminalArm& a : junction.arms) {
        const auto* deck = near.deckOf(a.road);
        const auto joins = junctionGrades(c, near, *a.road, deck);
        const double arc = a.first ? a.cut : town::arcLength(*a.road, node) - a.cut;
        const double lift = liftOf(a.road->kind) + town::kLayerLift * a.road->layer;
        auto& mouth = mouths.emplace_back();
        for (const double offset : pavementOffsets(*a.road)) {
            const auto p = node + a.along * a.cut + a.left() * offset;
            const double height = stripHeight(c, a.road->grade ? a.road : nullptr, deck, &joins, arc, p, lift);
            mouth.emplace_back(p, height);
        }
    }
    const auto fill = [&](const auto& a, const auto& b) {
        const auto uv = [&](glm::dvec2 p) { return glm::vec2(p - node) + glm::vec2(kJunctionUv, 0.0f); };
        c.m.surface = kAsphalt;
        c.m.tri(c.local(node, level), c.local(b.first, b.second), c.local(a.first, a.second),
                uv(node), uv(b.first), uv(a.first));
    };
    for (std::size_t i = 0; i < mouths.size(); ++i) {
        const auto& mouth = mouths[i];
        for (std::size_t k = 1; k < mouth.size(); ++k) fill(mouth[k - 1], mouth[k]);
        const std::size_t next = (i + 1) % mouths.size();
        const auto& a = junction.arms[i];
        const auto& b = junction.arms[next];
        const auto& [left, right] = junction.corners[i];
        double leftY = glm::mix(level, mouth.back().second, glm::dot(left - node, a.along) / a.cut);
        double rightY = glm::mix(level, mouths[next].front().second, glm::dot(right - node, b.along) / b.cut);
        if (left == right) leftY = rightY = (leftY + rightY) * 0.5;
        const bool bank = a.road->sidewalk == 0.0 && b.road->sidewalk == 0.0;
        const auto side = [&](const auto& p, const auto& q) {
            if (p.first == q.first) return;
            fill(p, q);
            if (c.lod == 2) return;
            const auto outward = glm::normalize(q.first - p.first);
            roadEdge(c, p.first, q.first, p.second, q.second, {float(outward.y), 0.0f, float(-outward.x)},
                     bank, false, false, true, false, false);
        };
        const std::pair l{left, leftY}, r{right, rightY};
        side(mouth.back(), l);
        side(l, r);
        side(r, mouths[next].front());
    }
}

} // namespace gen::roadparts
