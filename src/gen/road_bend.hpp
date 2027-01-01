#pragma once

#include "gen/road_junction.hpp"
#include "gen/road_paint.hpp"
#include "gen/walk_clearance.hpp"

namespace gen::roadparts {

// A clipped mitre leaves a sector between the outside edges. Sweep only
// that sector, so the top and the toe both meet the adjoining strips. A
// full disc would overhang the fill or cut through a graded junction.
template<class Height>
void outerBend(Ctx& c, glm::dvec2 node, glm::dvec2 from, glm::dvec2 to, double width0,
               double width1, bool graded, Height height, double arc = 0.,
               const std::vector<Line>* lines = nullptr, glm::dvec2 tip = {}, bool raised = false) {
    const double sweep = std::atan2(from.x * to.y - from.y * to.x, glm::dot(from, to));
    if (std::abs(sweep) < 1e-7) return;
    const bool mitred = tip != glm::dvec2(0.);
    const int steps = mitred ? 2 : int(std::ceil(std::abs(sweep) / (c.lod == 0 ? .16 : .32)));
    const double start = std::atan2(from.y, from.x);
    const auto uv = [&](glm::dvec2 q) { return glm::vec2(q - node) + glm::vec2(kJunctionUv, 0.f); };
    const auto centre = c.local(node, height(node, .5));
    const auto radius = [&](double f) {
        const double a = start + f * sweep;
        return glm::dvec2(std::cos(a), std::sin(a)) * glm::mix(glm::length(from), glm::length(to), f);
    };
    auto u = from, a = node + u * width0;
    double ya = height(a, 0.);
    for (int i = 1; i <= steps; ++i) {
        const double f = double(i) / steps;
        const auto v = i == steps ? to : mitred ? tip : radius(f);
        const auto b = node + v * glm::mix(width0, width1, f);
        const double yb = height(b, f);
        c.m.surface = c.asphalt;
        const auto va = c.local(a, ya), vb = c.local(b, yb);
        if (sweep > 0.) c.m.tri(centre, vb, va, uv(node), uv(b), uv(a));
        else c.m.tri(centre, va, vb, uv(node), uv(a), uv(b));
        if (!raised && c.lod < 2) {
            const bool mouth = lines && c.hideLine && c.hideLine((a + b) * .5);
            const auto n = glm::normalize(u + v);
            roadEdge(c, a, b, ya, yb, {float(n.x), 0.f, float(n.y)}, true, false, mouth,
                     graded, false, false, u, v);
        }
        if (c.markings && lines) for (const auto& line : *lines) {
            if (line.offset * sweep >= 0. || std::fmod(arc, line.period) > line.dash) continue;
            const double d = std::abs(line.offset);
            if (c.hideLine && c.hideLine(node + (u + v) * (.5 * d))) continue;
            const auto point = [&](glm::vec3 edge, double offset) {
                return glm::mix(centre, edge, float(offset / width0)) + glm::vec3(0, kMarkLift, 0);
            };
            const double l = d - kLineWidth * .5, r = d + kLineWidth * .5;
            c.m.surface = *line.surface;
            c.quad(point(va, l), point(va, r), point(vb, r), point(vb, l),
                   {0, 0}, {1, 0}, {1, 1}, {0, 1}, {0, 1, 0});
        }
        u = v, a = b, ya = yb;
    }
}

inline void bendPavement(Ctx& c, const town::Road& r, std::size_t i, double arc, double lift,
                         const std::vector<JunctionGrade>& joins, const std::vector<Line>& lines,
                         const town::Viaduct* deck = nullptr, double half = 0.) {
    if (!i || i + 1 == r.pts.size() || (r.sidewalk > 0. && c.lod < 2)) return;
    auto next = i + 1;
    while (next < r.pts.size() && r.pts[next] == r.pts[i]) ++next;
    if (next == r.pts.size()) return;
    const auto p = r.pts[i], a = p - r.pts[i - 1], b = r.pts[next] - p;
    const double cross = a.x * b.y - a.y * b.x;
    const double sign = cross > 0. ? -1. : 1.;
    if (glm::length(a) < 1e-9 || glm::length(b) < 1e-9) return;
    glm::dvec2 from, to;
    if (r.kind == RoadKind::Highway || deck) {
        from = town::motorwaySection(r, i);
        to = town::motorwaySection(r, i, nullptr, true);
    } else {
        const double m = halfTurn(r, i);
        from = (glm::dvec2(-a.y, a.x) - m * a) / glm::length(a);
        to = (glm::dvec2(-b.y, b.x) + m * b) / glm::length(b);
    }
    if (glm::distance(from, to) < 1e-7) return;
    glm::dvec2 tip{};
    if (r.sidewalk <= 0. && glm::dot(a, b) >= -.25 * glm::length(a) * glm::length(b)) {
        const auto n = glm::dvec2(-a.y, a.x) / glm::length(a);
        tip = sign * (from + to) / glm::dot(from + to, n);
    }
    const auto height = [&](glm::dvec2 q, double) {
        return stripHeight(c, r.grade ? &r : nullptr, deck, &joins, arc, q, lift);
    };
    if (!half) half=r.width*.5;
    outerBend(c, p, sign * from, sign * to, half, half,
              bool(r.grade), height, arc, &lines, tip, deck != nullptr);
}

inline void disc(Ctx& c, glm::dvec2 p, double r, double lift, const town::Road& road, double arc,
                 const std::vector<JunctionGrade>& joins, bool bank = false) {
    c.m.surface = c.asphalt;
    const int seg = r > 4.0 ? 16 : 12;
    const int rings = std::max(1, int(std::ceil(r / 3.0)));
    const auto height = [&](glm::dvec2 at) {
        return stripHeight(c, road.grade ? &road : nullptr, nullptr, &joins, arc, at, lift);
    };
    const auto at = [&](int ring, int k) {
        const double a = 2.0 * kPi * k / seg, rr = r * ring / rings;
        const glm::dvec2 q = p + rr * glm::dvec2(std::cos(a), std::sin(a));
        return c.local(q, height(q));
    };
    const auto uv = [&](int ring, int k) {
        const double a = 2.0 * kPi * k / seg, rr = r * ring / rings;
        return glm::vec2(kJunctionUv + float(rr * std::cos(a)), float(rr * std::sin(a)));
    };
    const glm::vec3 centre = c.local(p, height(p));
    const auto first=c.m.size();
    if(c.clearance && !road.grade) {
        c.clearance->cap=true;
        for(int k=0;k<seg;k+=2)
            c.clearance->add(centre,at(rings,k),at(rings,k+1),at(rings,k+2));
        c.clearance->cap=false;
    }
    for (int k = 0; k < seg; ++k) {
        c.m.tri(centre, at(1, k + 1), at(1, k), uv(0, 0), uv(1, k + 1), uv(1, k));
        for (int ring = 1; ring < rings; ++ring) {
            const glm::vec3 a = at(ring, k), b = at(ring, k + 1), d = at(ring + 1, k), e = at(ring + 1, k + 1);
            c.m.tri(a, b, e, uv(ring, k), uv(ring, k + 1), uv(ring + 1, k + 1));
            c.m.tri(a, e, d, uv(ring, k), uv(ring + 1, k + 1), uv(ring + 1, k));
        }
    }
    if(c.clearance && !c.lod && !bank)
        c.clearance->caps.push_back({first,c.m.size(),{centre.x,centre.z},float(r)});
    if (!bank) {
        if (c.lod == 2) return;
        for (int k = 0; k < seg; ++k) {
            const auto v = at(rings, k), w = at(rings, k + 1);
            const auto a = c.origin + glm::dvec2(v.x, v.z), b = c.origin + glm::dvec2(w.x, w.z);
            const auto mid = .5 * (a + b);
            if (.5 * (v.y + w.y) < c.island.ground(mid) + kSkirtDepth) continue;
            const auto n = glm::normalize(mid - p);
            roadEdge(c, a, b, v.y, w.y, {float(n.x), 0.f, float(n.y)}, false, false, true, false, false, false);
        }
        return;
    }
    c.m.surface = kBankSurface;
    const double sink = 0.08 + c.lodLift();
    const auto foot = [&](int k) {
        const double a = 2.0 * kPi * k / seg;
        const glm::dvec2 q = p + (r + kBank) * glm::dvec2(std::cos(a), std::sin(a));
        return std::pair{c.local(q, c.island.ground(q) - sink), glm::vec2(0.0f, c.city ? c.city->paved(q) : 0.0f)};
    };
    for (int k = 0; k < seg; ++k) {
        const auto [qa, ta] = foot(k);
        const auto [qb, tb] = foot(k + 1);
        const glm::dvec2 rim = p + r * glm::dvec2(std::cos(2.0 * kPi * k / seg), std::sin(2.0 * kPi * k / seg));
        const glm::vec2 t(0.0f, c.city ? c.city->paved(rim) : 0.0f);
        const auto start=c.m.size();
        c.quad(at(rings, k), at(rings, k + 1), qb, qa, t, t, tb, ta, glm::vec3(0.0f, 1.0f, 0.0f));
        if (c.crests) for (auto i=start;i<c.m.size();++i) {
            const auto v=c.m.vertices()[i].pos;
            if (v!=qa && v!=qb) c.crests->push_back(i);
        }
    }
}

// Skip caps wholly inside the surface of an at-grade through highway.
// The continuation beyond a highway end and a bridge overhead do not count.
inline bool highwayCovers(const Near& near, const town::Road& r, glm::dvec2 node) {
    for (const auto* other : near.roads) {
        if (other == &r || other->kind != RoadKind::Highway || other->width < r.width) continue;
        const auto& pts = other->pts;
        for (std::size_t j = 1; j < pts.size(); ++j) {
            const auto q = town::closestOnSegment(node, pts[j - 1], pts[j]);
            if (glm::distance(q, node) > .5 * (other->width - r.width)) continue;
            if (glm::distance(q, pts.front()) < .5 * r.width || glm::distance(q, pts.back()) < .5 * r.width) continue;
            if (!near.raisedAt(other, q)) return true;
        }
    }
    return false;
}

enum class EndCap { None, Junction, Loose };

struct EndConnection {
    const town::Road* mate = nullptr;
    bool paired = false, owner = false;
    glm::dvec2 a{}, b{};
    double half = 0., otherHalf = 0.;
};

inline EndConnection connection(const Near& near, const town::Road& r, std::size_t i) {
    EndConnection join;
    const auto node = r.pts[i];
    join.paired = !r.dirt;
    for (const auto* other : near.roads) {
        if (other == &r) { join.owner = !join.mate; continue; }
        for (std::size_t j = 1; j < other->pts.size(); ++j) {
            if (town::segmentDistance(node, other->pts[j - 1], other->pts[j]) >= .01) continue;
            if (near.raisedAt(other, node)) break;
            const bool terminal = node == other->pts.front() || node == other->pts.back();
            join.paired &= !join.mate && terminal && !other->dirt;
            join.mate = other;
            break;
        }
    }
    if (!join.paired || !join.mate) return join;
    const auto axis = [&](const town::Road& road) {
        const auto& pts = road.pts;
        return (node == pts.front() ? pts[1] : pts[pts.size() - 2]) - node;
    };
    join.a = axis(r);
    join.b = axis(*join.mate);
    if (glm::length(join.a) < 1e-9 || glm::length(join.b) < 1e-9) {
        join.paired = false;
        return join;
    }
    join.a = glm::normalize(join.a);
    join.b = glm::normalize(join.b);
    join.half = r.width * .5;
    join.otherHalf = join.mate->width * .5;
    // On a through alignment, spread the narrower approach to the full
    // mouth. A radial fan alone has zero area at a straight width change.
    const double alignment=-glm::dot(join.a,join.b);
    if (town::motorwayMerge(r,*join.mate,alignment))
        join.half=join.otherHalf=join.mate->halfCorridor();
    else if (town::motorwayMerge(*join.mate,r,alignment))
        join.half=join.otherHalf=r.halfCorridor();
    else if (alignment > .5 && r.sidewalk <= 0. && join.mate->sidewalk <= 0.)
        join.half = join.otherHalf = std::max(join.half, join.otherHalf);
    return join;
}

struct Taper {
    double start = 0., end = 0.;
    static constexpr double length = 2.*kRoadPiece;
    double next(double t, double stop, double len) const {
        if (start && t < length) stop = std::min(stop, length);
        if (end && t < len-length) stop = std::min(stop, len-length);
        return stop;
    }
    double offset(double t, double s, double len, double half) const {
        if (!(start || end)) return s;
        const double run = std::min(length, len);
        const double extra = start * std::max(0., 1.-t/run) + end * std::max(0., 1.-(len-t)/run);
        return s + extra * std::clamp(s/half, -1., 1.);
    }
};

inline double widening(const Near& near, const town::Road& r, std::size_t i) {
    if (r.dirt || r.sidewalk > 0.) return 0.;
    const auto node = r.pts[i];
    for (const auto* other : near.roads) {
        if (other->width <= r.width || (other->pts.front() != node && other->pts.back() != node)) continue;
        const auto join = connection(near, r, i);
        if (join.mate && join.paired && !near.raisedAt(&r, node)) return join.half - r.width * .5;
        break;
    }
    return 0.;
}

inline EndCap roadEnd(Ctx& c, const Near& near, const town::Road& r, std::size_t i) {
    if (i && near.hasBulb(&r)) return EndCap::None;
    const auto node = r.pts[i];
    if (highwayCovers(near, r, node)) return EndCap::None;
    const auto [mate, paired, owner, a, b, half, otherHalf] = connection(near, r, i);
    if (!mate) return EndCap::Loose;
    // Nearby sidewalks supply their own rounded corner. The distant mesh
    // omits the walks, so its road still needs the asphalt inside that arc.
    const bool walks = r.sidewalk > 0. && mate->sidewalk > 0.;
    if (!paired || (walks && c.lod < 2)) return r.grade ? EndCap::None : EndCap::Junction;
    if (!owner) return EndCap::None;
    const double sign = a.x * b.y > a.y * b.x ? -1. : 1.;
    const auto start = sign * glm::dvec2(-a.y, a.x);
    const auto end = sign * glm::dvec2(b.y, -b.x);
    glm::dvec2 tip{};
    const double cosine = glm::dot(start, end);
    if (!walks && cosine >= -.25 && cosine < 1. - 1e-8) {
        // Intersection of the two outer edge lines at their actual widths.
        const double u = half - cosine * otherHalf, v = otherHalf - cosine * half;
        if (u > 0. && v > 0.)
            tip = (start * u + end * v) / ((1. - cosine*cosine) * .5 * (half + otherHalf));
    }
    const auto top = [&](const town::Road& road, glm::dvec2 q) {
        const double lift = liftOf(road.kind) + town::kLayerLift * road.layer;
        if (!road.grade) return c.street(q, lift);
        return road.gradeAt(town::arcLength(road, node)) + lift + (road.highwayRoute() ? 0. : c.lodLift());
    };
    outerBend(c, node, start, end, half, otherHalf, r.grade || mate->grade,
              [&](glm::dvec2 q, double f) { return glm::mix(top(r, q), top(*mate, q), f); }, 0., nullptr, tip);
    return EndCap::None;
}

void addPolyline(Ctx&, const Near&, const town::Road&, const std::vector<TerminalJunction>&);

}
