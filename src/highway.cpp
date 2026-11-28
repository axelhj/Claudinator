// The highway (pure): one main road becomes a 2 x 2 lane highway, and where it crosses streets
// it rises over them on a viaduct (see roads.hpp: Viaduct, pickHighway).
#include "roads.hpp"

#include <algorithm>
#include <cmath>

namespace town {
namespace {

constexpr double kFootMargin = 20.0;  // m between a ramp's foot and a junction or the road's end
constexpr double kUnderClear = 14.0;  // m of plateau either side of a street passing under

std::vector<double> arcs(const Road& r) {
    std::vector<double> at(r.pts.size(), 0.0);
    for (std::size_t i = 1; i < r.pts.size(); ++i) at[i] = at[i - 1] + glm::length(r.pts[i] - r.pts[i - 1]);
    return at;
}

glm::dvec2 pointAt(const Road& r, const std::vector<double>& at, double s) {
    const std::size_t i = std::clamp<std::size_t>(std::size_t(std::upper_bound(at.begin(), at.end(), s) - at.begin()), 1, r.pts.size() - 1);
    const double seg = at[i] - at[i - 1];
    return glm::mix(r.pts[i - 1], r.pts[i], seg > 0.0 ? std::clamp((s - at[i - 1]) / seg, 0.0, 1.0) : 0.0);
}

struct Candidate {
    double s0 = 0.0, s1 = 0.0, score = 1e18;
    std::vector<double> under;
    std::vector<glm::dvec2> underAt;
};

// Where road ri could rise over a run of the streets it crosses: one stretch, its feet clear of
// the road's ends and of every junction, main-road crossing or other street crossing on it.
Candidate evaluate(const RoadNet& net, std::size_t ri) {
    const Road& r = net.roads[ri];
    const std::vector<double> at = arcs(r);
    const double len = at.back();
    std::vector<double> fixed{0.0, len};  // junctions and main-road crossings: at grade
    std::vector<std::pair<double, glm::dvec2>> streets;
    for (std::size_t j = 0; j < net.roads.size(); ++j) {
        if (j == ri) continue;
        const Road& o = net.roads[j];
        for (std::size_t k = 1; k < r.pts.size(); ++k)
            for (std::size_t m = 1; m < o.pts.size(); ++m) {
                const auto x = segmentCross(r.pts[k - 1], r.pts[k], o.pts[m - 1], o.pts[m]);
                if (!x) continue;
                const double s = at[k - 1] + x->x * (at[k] - at[k - 1]);
                const bool proper = x->x > 1e-6 && x->x < 1.0 - 1e-6 && x->y > 1e-6 && x->y < 1.0 - 1e-6;
                if (proper && j != 0) streets.push_back({s, r.pts[k - 1] + (r.pts[k] - r.pts[k - 1]) * x->x});
                else fixed.push_back(s);
            }
    }
    std::sort(streets.begin(), streets.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    const bool intoTown = glm::length(r.pts.front() - grid::kTownCentre) < 900.0 || glm::length(r.pts.back() - grid::kTownCentre) < 900.0;
    Candidate best;
    for (std::size_t a = 0; a < streets.size(); ++a)
        for (std::size_t b = a; b < streets.size(); ++b) {
            const double s0 = streets[a].first - kUnderClear - kRampLength, s1 = streets[b].first + kUnderClear + kRampLength;
            if (s0 < kFootMargin || s1 > len - kFootMargin || s1 - s0 > 1000.0) continue;
            const auto inside = [&](double s) { return s > s0 - kFootMargin && s < s1 + kFootMargin; };
            if (std::any_of(fixed.begin(), fixed.end(), inside)) continue;
            bool others = false;  // a street crossing left at grade within the stretch
            for (std::size_t k = 0; k < streets.size(); ++k) others = others || ((k < a || k > b) && inside(streets[k].first));
            if (others) continue;
            const double score = glm::length(pointAt(r, at, (s0 + s1) * 0.5) - grid::kTownCentre) +
                                 (intoTown ? 0.0 : 600.0) - 50.0 * double(b - a);
            if (score >= best.score) continue;
            best.s0 = s0, best.s1 = s1, best.score = score;
            best.under.clear(), best.underAt.clear();
            for (std::size_t k = a; k <= b; ++k) best.under.push_back(streets[k].first), best.underAt.push_back(streets[k].second);
        }
    return best;
}

}  // namespace

double roadHeight(const terrain::Island& island, glm::dvec2 p) {
    double h = island.ground(p);
    for (const glm::dvec2 d : {glm::dvec2(4, 0), glm::dvec2(-4, 0), glm::dvec2(0, 4), glm::dvec2(0, -4)})
        h = std::max(h, island.ground(p + d));
    return h + 0.12;
}

double arcLength(const Road& r, glm::dvec2 p) {
    double best = 1e18, s = 0.0, walked = 0.0;
    for (std::size_t k = 1; k < r.pts.size(); ++k) {
        const glm::dvec2 a = r.pts[k - 1], b = r.pts[k];
        const double len = glm::length(b - a);
        const glm::dvec2 q = closestOnSegment(p, a, b);
        if (const double d = glm::length(q - p); d < best) best = d, s = walked + glm::length(q - a);
        walked += len;
    }
    return s;
}

double surfaceHeight(const terrain::Island& island, const RoadNet& net, int road, glm::dvec2 p) {
    const double ground = roadHeight(island, p);
    for (const Viaduct& v : net.viaducts)
        if (road >= 0 && v.road == std::size_t(road)) return v.top(arcLength(net.roads[v.road], p), ground);
    return ground;
}

double Viaduct::ease(double s) const {
    if (s <= s0 || s >= s1) return 0.0;
    // A constant grade between vertical curves (parabolas) over the first and last 20 %.
    const double f = std::clamp(std::min(s - s0, s1 - s) / kRampLength, 0.0, 1.0);
    constexpr double c = 0.2, k = 1.0 / (1.0 - c);  // k: the steepest slope, in rise per ramp
    if (f < c) return k * f * f / (2.0 * c);
    if (f > 1.0 - c) return 1.0 - k * (1.0 - f) * (1.0 - f) / (2.0 * c);
    return k * (f - c * 0.5);
}

double Viaduct::top(double s, double ground) const {
    const double e = ease(s);
    if (e <= 0.0) return ground;
    const double base = glm::mix(h0, h1, std::clamp((s - s0) / (s1 - s0), 0.0, 1.0));
    return glm::mix(ground, base, e) + rise * e;
}

void pickHighway(RoadNet& net, const terrain::Island& island) {
    std::size_t best = 0;
    Candidate bc;
    for (std::size_t i = 1; i < net.roads.size(); ++i) {
        const Road& r = net.roads[i];
        if (r.hood >= 0 || r.kind != RoadKind::Arterial || r.pts.size() < 2) continue;
        const Candidate c = evaluate(net, i);
        if (c.score < bc.score) bc = c, best = i;
    }
    if (best == 0) return;  // none fits: no highway
    bc.s0 = std::floor(bc.s0 / 8.0) * 8.0, bc.s1 = std::ceil(bc.s1 / 8.0) * 8.0;  // on the 8 m points
    Road& r = net.roads[best];
    r.kind = RoadKind::Highway;
    r.width = kHighwayWidth;
    // Points every 8 m over the stretch, so the deck's profile is followed.
    std::vector<double> at = arcs(r);
    std::vector<glm::dvec2> pts;
    for (std::size_t k = 0; k < r.pts.size(); ++k) {
        pts.push_back(r.pts[k]);
        if (k + 1 == r.pts.size()) break;
        for (double s = std::ceil(at[k] / 8.0) * 8.0; s < at[k + 1] - 0.5; s += 8.0)
            if (s > at[k] + 0.5 && s > bc.s0 - 1.0 && s < bc.s1 + 1.0) pts.push_back(pointAt(r, at, s));
    }
    r.pts = std::move(pts);
    at = arcs(r);

    Viaduct v;
    v.road = best;
    v.s0 = bc.s0, v.s1 = bc.s1;
    v.under = bc.under;
    std::sort(v.under.begin(), v.under.end());
    v.h0 = roadHeight(island, pointAt(r, at, v.s0));
    v.h1 = roadHeight(island, pointAt(r, at, v.s1));
    const auto base = [&](double s) { return glm::mix(v.h0, v.h1, (s - v.s0) / (v.s1 - v.s0)); };
    // High enough for kClearance under the girders at every street, and over the ground.
    for (std::size_t k = 0; k < bc.under.size(); ++k)
        v.rise = std::max(v.rise, roadHeight(island, bc.underAt[k]) + kClearance + kDeckDepth - base(bc.under[k]));
    for (double s = v.s0 + kRampLength; s < v.s1 - kRampLength; s += 4.0)
        v.rise = std::max(v.rise, roadHeight(island, pointAt(r, at, s)) + kDeckDepth + 1.0 - base(s));
    // Abutments: the first and last road vertex with the deck kOpenHeight over the ground.
    v.a0 = v.s1, v.a1 = v.s0;
    for (std::size_t k = 0; k < r.pts.size(); ++k) {
        if (!v.over(at[k])) continue;
        if (v.top(at[k], roadHeight(island, r.pts[k])) - island.ground(r.pts[k]) < kOpenHeight) continue;
        v.a0 = std::min(v.a0, at[k]), v.a1 = std::max(v.a1, at[k]);
    }
    net.viaducts.push_back(std::move(v));
}

}  // namespace town
