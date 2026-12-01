// Road network building blocks (pure): downtown links past the ring, ring arterials for the
// near neighbourhoods, and junctions where main roads cross other roads (see roads.hpp).
#include "roads.hpp"

#include "airfields.hpp"

#include "rng.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace town {
namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kLinkReach = 450.0;  // m a downtown street may carry on to another's
constexpr double kLinkCone = 35.0;    // degrees off its own heading
constexpr double kSnap = 3.0;         // m: a crossing this near a vertex uses it

glm::dvec2 nearestOf(const std::vector<glm::dvec2>& pts, glm::dvec2 p) {
    return *std::min_element(pts.begin(), pts.end(), [&](glm::dvec2 a, glm::dvec2 b) { return glm::length(a - p) < glm::length(b - p); });
}

// The first proper crossing of roads a and b (from segment ka / kb on) that `skip` leaves, as
// the shared point put into both; false if there is none.
template <class Skip>
bool nodeOne(Road& a, Road& b, const Skip& skip) {
    for (std::size_t ka = 1; ka < a.pts.size(); ++ka) {
        const glm::dvec2 a0 = a.pts[ka - 1], a1 = a.pts[ka];
        for (std::size_t kb = 1; kb < b.pts.size(); ++kb) {
            const glm::dvec2 b0 = b.pts[kb - 1], b1 = b.pts[kb];
            const auto x = segmentCross(a0, a1, b0, b1);
            if (!x) continue;
            const glm::dvec2 p = a0 + (a1 - a0) * x->x;
            if (skip(p)) continue;
            // Already sharing a vertex there (a junction): nothing to do.
            const auto near = [&](glm::dvec2 q) { return glm::length(q - p) < 1e-6; };
            if ((near(a0) || near(a1)) && (near(b0) || near(b1))) continue;
            // A vertex of either within kSnap: both meet on it.
            glm::dvec2 at = p;
            for (const glm::dvec2 q : {b0, b1, a0, a1})
                if (glm::length(q - p) < kSnap) {
                    at = q;
                    break;
                }
            bool changed = false;
            for (auto [r, k, q0, q1] : {std::tuple{&a, ka, a0, a1}, std::tuple{&b, kb, b0, b1}}) {
                if (at == q0 || at == q1) continue;
                r->pts.insert(r->pts.begin() + std::ptrdiff_t(k), at);
                changed = true;
            }
            if (changed) return true;
        }
    }
    return false;
}

}  // namespace

void linkDowntown(RoadNet& net, const terrain::Island& island, const std::vector<Neighbourhood>& hoods,
                  const std::vector<std::vector<glm::dvec2>>& verts) {
    std::vector<int> perHood(hoods.size(), 0);
    std::vector<glm::dvec2> starts;
    const std::size_t n = net.roads.size();
    for (std::size_t i = 1; i < n; ++i) {
        if (net.roads[i].hood != 0) continue;
        for (const bool back : {false, true}) {
            const Road& r = net.roads[i];
            const glm::dvec2 e = back ? r.pts.back() : r.pts.front(), prev = back ? r.pts[r.pts.size() - 2] : r.pts[1];
            const glm::dvec2 out = e - grid::kTownCentre;
            const double deg = std::clamp(ringDegrees(island, e), kRingArc0, kRingArc1);
            if (glm::length(out) < ringRadius(island, hoods, deg) - 5.0) continue;  // inside the ring
            const glm::dvec2 dir = glm::normalize(e - prev);
            if (glm::dot(dir, glm::normalize(out)) < 0.5) continue;  // not heading out
            if (std::any_of(starts.begin(), starts.end(), [&](glm::dvec2 s) { return glm::length(s - e) < 120.0; })) continue;
            double best = kLinkReach;
            std::size_t bh = 0;
            glm::dvec2 to(0.0);
            for (std::size_t h = 1; h < hoods.size(); ++h) {
                if (perHood[h] >= 2) continue;
                for (const glm::dvec2 v : verts[h]) {
                    const double d = glm::length(v - e);
                    if (d < 25.0 || d >= best) continue;
                    if (glm::dot(dir, (v - e) / d) < std::cos(kLinkCone * kPi / 180.0)) continue;
                    best = d, bh = h, to = v;
                }
            }
            if (bh == 0) continue;
            ++perHood[bh];
            starts.push_back(e);
            net.roads.push_back({RoadKind::Arterial, kArterialWidth, 0.0, -1, false, {e, to}});
        }
    }
}

void ringArterials(RoadNet& net, const terrain::Island& island, const std::vector<Neighbourhood>& hoods,
                   const std::vector<std::vector<glm::dvec2>>& verts, const std::vector<bool>& linked) {
    const std::vector<glm::dvec2> ring = net.roads[0].pts;
    for (std::size_t h = 1; h < hoods.size(); ++h) {
        if (linked[h] || hoods[h].suburb || verts[h].empty()) continue;
        if (glm::length(hoods[h].centre - grid::kTownCentre) > kRingArterialReach) continue;
        const glm::dvec2 a = nearestOf(ring, hoods[h].centre), b = nearestOf(verts[h], a);
        Rng r(rng::hash(island.seed(), 0xA27F, h));
        const glm::dvec2 side = glm::dvec2(a.y - b.y, b.x - a.x) * double(r.uniform(-0.1f, 0.1f));
        net.roads.push_back({RoadKind::Arterial, kArterialWidth, 0.0, -1, false, {a, (a + b) * 0.5 + side, b}});
    }
}

void nodeCrossings(RoadNet& net, bool startsWithRing) {
    std::vector<Road>& roads = net.roads;
    const auto box = [](const Road& r, glm::dvec2& lo, glm::dvec2& hi) {
        lo = glm::dvec2(1e18), hi = glm::dvec2(-1e18);
        for (const glm::dvec2& p : r.pts) lo = glm::min(lo, p), hi = glm::max(hi, p);
    };
    const std::size_t first = startsWithRing ? 1 : 0;
    for (std::size_t i = first; i < roads.size(); ++i) {
        if (roads[i].hood >= 0) continue;  // main roads (not the ring) against every other road
        for (std::size_t j = 0; j < roads.size(); ++j) {
            if (j == i || (roads[j].hood < 0 && j >= first && j < i)) continue;  // main pairs once
            glm::dvec2 alo, ahi, blo, bhi;
            box(roads[i], alo, ahi);
            box(roads[j], blo, bhi);
            if (alo.x > bhi.x || blo.x > ahi.x || alo.y > bhi.y || blo.y > ahi.y) continue;
            // Streets under a viaduct stay apart.
            const Viaduct* v = nullptr;
            for (const Viaduct& w : net.viaducts)
                if (w.road == i || w.road == j) v = &w;
            const auto skip = [&](glm::dvec2 p) { return v && v->over(arcLength(roads[v->road], p)); };
            for (int guard = 0; guard < 16 && nodeOne(roads[i], roads[j], skip); ++guard) {
            }
        }
    }
}

void linkAirfields(RoadNet& net, const std::vector<Airfield>& airfields) {
    for (const Airfield& a : airfields) {
        const glm::dvec2 gate = a.gate(), behind = a.at(kGateU, a.apronTo() + 40.0);
        double best = std::numeric_limits<double>::max();
        std::size_t road = 0, seg = 0;
        glm::dvec2 at{0.0};
        for (const bool highways : {false, true}) {
            if (best < 1e17) break;
            for (std::size_t i = 0; i < net.roads.size(); ++i) {
                const Road& r = net.roads[i];
                if (r.hood >= 0 || r.kind != (highways ? RoadKind::Highway : RoadKind::Arterial)) continue;
                if (std::any_of(net.viaducts.begin(), net.viaducts.end(), [&](const Viaduct& v) { return v.road == i; })) continue;
                for (std::size_t k = 1; k < r.pts.size(); ++k) {
                    const glm::dvec2 p = r.pts[k - 1], d = r.pts[k] - p;
                    const glm::dvec2 q = p + d * std::clamp(glm::dot(behind - p, d) / std::max(glm::dot(d, d), 1e-9), 0.0, 1.0);
                    const double e = glm::length(q - behind);
                    if (e < best && a.local(q).y > a.apronFrom() + 20.0 && !a.covers(q, 30.0)) best = e, road = i, seg = k, at = q;
                }
            }
        }
        if (best > 1e17) continue;
        std::vector<glm::dvec2>& pts = net.roads[road].pts;
        if (glm::length(at - pts[seg - 1]) < kSnap) at = pts[seg - 1];
        else if (glm::length(at - pts[seg]) < kSnap) at = pts[seg];
        else pts.insert(pts.begin() + std::ptrdiff_t(seg), at);
        Road r{RoadKind::Arterial, kCountryWidth, 0.0, -1, false, {at}};
        r.town = -1;
        const double len = glm::length(behind - at);
        for (int i = 1, n = int(len / 150.0); i < n; ++i) r.pts.push_back(glm::mix(at, behind, double(i) / n));
        if (len > 5.0) r.pts.push_back(behind);
        r.pts.push_back(gate);
        net.roads.push_back(std::move(r));
    }
}

}  // namespace town
