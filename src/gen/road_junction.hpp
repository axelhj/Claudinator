#pragma once

#include "gen/embankment.hpp"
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

inline void roadSpans(Ctx& c,const town::RoadNet& net,std::uint64_t id) {
    c.spans.clear();
    if (c.lod && id<net.roads.size())
        for (const auto& v:net.viaducts) if (v.road==id) c.spans.emplace_back(v.s0,v.s1);
}

// The terrain needs a little separation at coarse detail, an elevated
// deck does not. Use distance along the road so both edges of an oblique
// approach reach the real abutment height at the same cross-section.
inline double stripLift(const Ctx& c,double s) {
    double gap=24.;
    for (const auto& span:c.spans) gap=std::min(gap,std::max(span.x-s,s-span.y));
    return c.lodLift()*glm::smoothstep(0.,24.,gap);
}
inline double stripHeight(const Ctx& c, const town::Road* graded, const town::Viaduct* deck,
                          const std::vector<JunctionGrade>* joins, double s, glm::dvec2 p, double lift) {
    const double extra=c.spans.empty() ? c.lodLift() : stripLift(c,s);
    if (!graded && !deck) return c.street(p,lift)+(extra-c.lodLift());
    const double g = graded ? graded->gradeAt(s) : roadHeight(c.island, p);
    const double base = (deck && !graded ? deck->top(s, g) : g) + lift;
    return (joins ? junctionHeight(*joins, s, p, base, c) : base) + extra;
}

// The junction and incoming strip must sample the same cross-section,
// including the finer street mesh used next to a graded road.
inline std::vector<double> pavementOffsets(const Ctx& c, const town::Road& r, glm::dvec2 p, glm::dvec2 q) {
    const double half = r.width * 0.5;
    if (r.kind == RoadKind::Highway) return {-half, -1.5, 1.5, half};
    if (r.grade || !c.surface || !c.surface->nearby(
            town::closestOnSegment(c.origin + grid::kCellSize * .5, p, q), glm::distance(p, q) + 24.))
        return {-half, 0., half};
    const int bands = int(std::ceil(half / 2.));
    std::vector<double> offsets;
    for (int j = -bands; j <= bands; ++j) offsets.push_back(half * j / bands);
    return offsets;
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
                     bool closeA, bool closeB, glm::dvec2 toeA = {}, glm::dvec2 toeB = {},
                     double limitA = 1e9, double limitB = 1e9) {
    c.m.surface = walk ? kKerb : mouth ? kAsphalt : kRoadEdge;
    const double lowA = std::min(ya - kSkirtDepth, c.island.ground(a) - 0.22);
    const double lowB = std::min(yb - kSkirtDepth, c.island.ground(b) - 0.22);
    c.quad(c.local(a, lowA), c.local(b, lowB), c.local(b, yb), c.local(a, ya),
           {0, 0}, {1, 0}, {1, 1}, {0, 1}, outward);
    if (!bank || mouth) return;
    const auto foot = [&](glm::dvec2 p, double y, glm::dvec2 toe, double limit) {
        const double drop = graded ? std::max(0.0, y - c.island.ground(p)) : 0.0;
        if (toe == glm::dvec2(0)) toe = {outward.x, outward.z};
        double run=std::min(limit,bankRun(drop));
        if(c.rail && drop>.3) run=railLimit(*c.rail,p,toe,y,run);
        return p+toe*run;
    };
    const auto qa = foot(a, ya, toeA, limitA), qb = foot(b, yb, toeB, limitB);
    const auto paved = [&](glm::dvec2 p) { return c.city ? c.city->paved(p) : 0.0f; };
    const double sink = 0.08 + c.lodLift();
    const auto footA = c.local(qa, c.island.ground(qa) - sink), footB = c.local(qb, c.island.ground(qb) - sink);
    roadparts::bank(c, a, b, ya, yb, qa, qb, graded);

    const auto start=c.m.size();
    if (closeA) c.m.tri(c.local(a, ya), footA, c.local(a, lowA), {0, paved(a)}, {0, paved(qa)}, {0, paved(a)});
    if (closeB) c.m.tri(c.local(b, yb), c.local(b, lowB), footB, {0, paved(b)}, {0, paved(b)}, {0, paved(qb)});
    if (c.crests) for (auto k=start;k<c.m.size();k+=3) c.crests->push_back(k);
}

struct TerminalArm {
    const town::Road* road;
    glm::dvec2 along;
    double length, angle;
    bool forward;
    double cut = 0.0;

    glm::dvec2 left() const { return {-along.y, along.x}; }
};

struct TerminalJunction {
    glm::dvec2 node;
    std::vector<TerminalArm> arms;

    std::vector<std::pair<glm::dvec2, glm::dvec2>> corners;
};

inline bool findTerminalMouths(const Ctx& c, const Near& near, TerminalJunction& junction) {
    auto& arms = junction.arms;
    const auto node = junction.node;
    for (const town::Road* r : near.roads) {
        if (r->pts.size() < 2) continue;
        const auto vertex = std::find(r->pts.begin(), r->pts.end(), node);
        if (vertex == r->pts.end()) continue;
        if (r->dirt || (r->kind==RoadKind::Collector && r->width<5.) || near.hasBulb(r)) return false;
        // A road passing through the node has two mouths. Trim both
        // strips so their shared bend cannot cut across the junction.
        const bool through = vertex != r->pts.begin() && vertex != r->pts.end() - 1;
        if (through && (r->kind == RoadKind::Highway || r->sidewalk > 0.)) return false;
        if (through && std::abs(halfTurn(*r, std::size_t(vertex - r->pts.begin()), true))*r->width > kRoadPiece)
            return false;
        for (const bool forward : {false, true}) {
            if (forward ? vertex == r->pts.end() - 1 : vertex == r->pts.begin()) continue;
            const auto axis = vertex[forward ? 1 : -1] - node;
            const double len = glm::length(axis);
            if (len <= kRoadPiece) return false;
            const auto d = axis / len;
            arms.push_back({r, d, len, std::atan2(d.y, d.x), forward});
        }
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
        // Give the crown room to meet the outer shoulder on a slope.
        // A one-metre leftover triangle at a skew approach can be almost vertical.
        a.cut += a.road->sidewalk > 0. ? 1. : 4.;
        // A short urban block can end just outside the intersection.
        // Leave the half-segment limit in place for mitred countryside roads.
        const double room = a.road->sidewalk > 0. && a.road->pts.size() > 2 ? a.length - .25 : .5 * a.length;
        if (a.cut > kMaxTerminalTrim || a.cut >= room) return false;
        const double arc = town::arcLength(*a.road, node);
        const double mouth = arc + (a.forward ? a.cut : -a.cut);
        if (near.deckOf(a.road, std::min(arc, mouth), std::max(arc, mouth))) return false;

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
            if (!findTerminalMouths(c, near, junction)) continue;
            // A fan requires an exact, complete star. Rounded junction
            // keys can collect extra arms a fraction of a millimetre away.
            if (!c.lod && std::any_of(near.roads.begin(),near.roads.end(),[&](const auto* other) {
                return std::any_of(other->pts.begin(),other->pts.end(),[&](auto p) {
                    return p!=node && glm::length(p-node)<.025;
                });
            })) continue;
            junctions.push_back(std::move(junction));
        }
    }
    return junctions;
}

inline glm::dvec2 terminalTrim(const std::vector<TerminalJunction>& junctions, const town::Road& road, glm::dvec2 node) {
    glm::dvec2 trim(0.0);
    for (const auto& junction : junctions) {
        if (junction.node != node) continue;
        for (const TerminalArm& a : junction.arms)
            if (a.road == &road) trim[a.forward ? 0 : 1] = a.cut;
    }
    return trim;
}

inline void addTerminalPavement(Ctx& c, const Near& near, const TerminalJunction& junction) {
    const auto node = junction.node;
    const double level = town::roadHeight(c.island, node) + liftOf(RoadKind::Highway) + c.lodLift();
    std::vector<std::vector<std::pair<glm::dvec2, double>>> mouths;
    for (const TerminalArm& a : junction.arms) {
        auto arm = c;
        if (a.road->highwayRoute()) arm.lod = 0;
        const auto joins = junctionGrades(arm, near, *a.road);
        const double arc = town::arcLength(*a.road, node) + (a.forward ? a.cut : -a.cut);
        const auto* deck = near.deckOf(a.road, arc, arc);
        const double lift = liftOf(a.road->kind) + town::kLayerLift * a.road->layer;
        auto& mouth = mouths.emplace_back();
        for (const double offset : pavementOffsets(arm, *a.road, node, node + a.along * a.length)) {
            const auto p = node + a.along * a.cut + a.left() * offset;
            const double height = stripHeight(arm, a.road->grade ? a.road : nullptr, deck, &joins, arc, p, lift);
            mouth.emplace_back(p, height);
        }
    }
    std::vector<std::size_t> fan;
    const auto fill = [&](const auto& a, const auto& b) {
        const auto uv = [&](glm::dvec2 p) { return glm::vec2(p - node) + glm::vec2(kJunctionUv, 0.0f); };
        c.m.surface = kAsphalt;
        const auto start = c.m.size();
        c.m.tri(c.local(node, level), c.local(b.first, b.second), c.local(a.first, a.second),
                uv(node), uv(b.first), uv(a.first));
        if (c.m.size() > start) fan.push_back(start);
    };
    for (std::size_t i = 0; i < mouths.size(); ++i) {
        const auto& mouth = mouths[i];
        for (std::size_t k = 1; k < mouth.size(); ++k) fill(mouth[k - 1], mouth[k]);
        const std::size_t next = (i + 1) % mouths.size();
        const auto& a = junction.arms[i];
        const auto& b = junction.arms[next];
        const auto& [left, right] = junction.corners[i];
        const double u = glm::dot(left - node, a.along), v = glm::dot(right - node, b.along);
        double leftY = glm::mix(level, mouth.back().second, u / a.cut);
        double rightY = glm::mix(level, mouths[next].front().second, v / b.cut);
        if (left == right) {
            // Share the height mismatch in proportion to triangle area so
            // the two transverse gradients at this corner stay balanced.
            const double areaA = (a.cut - u) * a.road->width, areaB = (b.cut - v) * b.road->width;
            leftY = rightY = glm::mix(leftY, rightY, areaA / (areaA + areaB));
        }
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
    // The junction is one continuous surface. Blend only the asphalt fan
    // so small shoulder triangles don't leave dark wedges across it.
    auto& vertices = c.m.vertices();
    const auto weighted = [&](std::size_t i) {
        const auto p = vertices[i].pos;
        return glm::cross(vertices[i + 1].pos - p, vertices[i + 2].pos - p);
    };
    glm::vec3 sum(0.f);
    for (auto i : fan) sum += weighted(i);
    if (sum.y <= 1e-5f) return;
    for (std::size_t k = 0; k < fan.size(); ++k) {
        const auto i = fan[k], next = fan[(k + 1) % fan.size()];
        vertices[i].normal = glm::normalize(sum);
        const auto edge = weighted(i) + weighted(next);
        if (edge.y > 1e-5f) vertices[i + 1].normal = vertices[next + 2].normal = glm::normalize(edge);
    }
}

}
