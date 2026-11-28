#include "tracks.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <set>

namespace town {
namespace {

constexpr double kCorner = 7.0;  // m, the radius corners are rounded to

// The nearest point of each road, nearest first: the 12 nearest streets and every main road
// within three times kFarmReach (none further: not kilometres along field edges).
std::vector<glm::dvec2> nearestRoads(const RoadNet& net, glm::dvec2 p) {
    std::vector<glm::dvec2> out, main;
    // Roads by the distance to their bounds (never more than to the road), nearest first:
    // past both the 12th nearest found and three times kFarmReach, no road can count.
    std::vector<std::pair<double, std::size_t>> order;
    for (std::size_t i = 0; i < net.roads.size(); ++i) {
        const RoadNet::Box b = i < net.bounds.size() ? net.bounds[i] : RoadNet::Box{glm::dvec2(-1e18), glm::dvec2(1e18)};
        const double bound = glm::length(glm::max(glm::max(b.lo - p, p - b.hi), 0.0));
        if (bound <= 3.0 * kFarmReach) order.push_back({bound, i});  // no road further counts
    }
    std::sort(order.begin(), order.end());
    std::vector<double> found;  // the non-main roads' distances, a max-heap of the 12 nearest
    for (const auto& [bound, i] : order) {
        if (found.size() >= 12 && bound > found.front()) break;
        const Road& r = net.roads[i];
        double best = std::numeric_limits<double>::max();
        glm::dvec2 at{0.0};
        for (std::size_t k = 1; k < r.pts.size(); ++k) {
            const glm::dvec2 x = closestOnSegment(p, r.pts[k - 1], r.pts[k]);
            if (glm::length(x - p) < best) best = glm::length(x - p), at = x;
        }
        if (r.pts.empty()) continue;
        (r.hood < 0 ? main : out).push_back(at);
        if (r.hood >= 0) {
            found.push_back(best), std::push_heap(found.begin(), found.end());
            if (found.size() > 12) std::pop_heap(found.begin(), found.end()), found.pop_back();
        }
    }
    const auto nearer = [&](glm::dvec2 a, glm::dvec2 b) { return glm::length(a - p) < glm::length(b - p); };
    std::sort(out.begin(), out.end(), nearer);
    if (out.size() > 12) out.resize(12);
    for (const glm::dvec2 m : main)
        if (glm::length(m - p) < 3.0 * kFarmReach) out.push_back(m);
    std::sort(out.begin(), out.end(), nearer);
    return out;
}

// The farm-grid route from the site to t: along v out of the yard, then along field edges;
// or (`direct`) straight on from the yard's edge.
std::vector<glm::dvec2> route(const Farm& f, glm::dvec2 t, bool direct) {
    const glm::dvec2 l = f.local(t);
    const double eb0 = l.y > 0.5 ? 1.0 : 0.0, ea = std::round(l.x), eb = std::round(l.y);
    std::vector<glm::dvec2> local{{0.5, 0.5}, {0.5, eb0}, {ea, eb0}, {ea, eb}, {l.x, eb}, l};
    if (direct) local = {{0.5, 0.5}, {0.5, eb0}, l};
    std::vector<glm::dvec2> out;
    for (std::size_t i = 0; i < local.size(); ++i) {
        const glm::dvec2 w = f.pos(local[i].x, local[i].y);
        if (out.empty() || glm::length(w - out.back()) > 1.0) out.push_back(w);
        else if (i + 1 == local.size() && out.size() > 1) out.back() = w;  // the end (on the road) stays
    }
    return out;
}

// Cut at the first road the route crosses (not counting the yard's first 10 m).
void endAtRoad(const RoadNet& net, std::vector<glm::dvec2>& pts) {
    double walked = 0.0;
    for (std::size_t i = 1; i < pts.size(); ++i) {
        const glm::dvec2 p = pts[i - 1], q = pts[i];
        double bestT = 2.0;
        const glm::dvec2 lo = glm::min(p, q), hi = glm::max(p, q);
        for (std::size_t ri = 0; ri < net.roads.size(); ++ri) {
            const Road& r = net.roads[ri];
            if (ri < net.bounds.size() && (glm::any(glm::lessThan(net.bounds[ri].hi, lo)) || glm::any(glm::greaterThan(net.bounds[ri].lo, hi))))
                continue;  // its bounds miss the step's
            for (std::size_t k = 1; k < r.pts.size(); ++k)
                if (const auto x = segmentCross(p, q, r.pts[k - 1], r.pts[k]); x && x->x < bestT &&
                                                                                walked + x->x * glm::length(q - p) > 10.0)
                    bestT = x->x;
        }
        walked += glm::length(q - p);
        if (bestT <= 1.0) {
            pts[i] = p + (q - p) * bestT;
            pts.resize(i + 1);
            return;
        }
    }
}

// On land (looked at every 16 m), never through built land (every 8 m; but near its end,
// where it meets a street).
bool fits(const terrain::Island& island, const std::vector<Neighbourhood>& hoods, const std::vector<glm::dvec2>& pts) {
    double total = 0.0;
    for (std::size_t i = 1; i < pts.size(); ++i) total += glm::length(pts[i] - pts[i - 1]);
    double walked = 0.0;
    for (std::size_t i = 1; i < pts.size(); ++i) {
        const double len = glm::length(pts[i] - pts[i - 1]);
        int k = 0;
        for (double s = 0.0; s < len; s += 8.0, ++k) {
            const glm::dvec2 p = pts[i - 1] + (pts[i] - pts[i - 1]) * (s / len);
            if (k % 2 == 0 && island.ground(p) < 1.0) return false;
            const Region r = hoodAt(island, hoods, p);
            if (r.hood >= 0 && !r.green && total - (walked + s) > 30.0) return false;
        }
        walked += len;
    }
    return true;
}

// Corners rounded: each inner point becomes an arc of radius up to kCorner.
std::vector<glm::dvec2> rounded(const std::vector<glm::dvec2>& pts) {
    std::vector<glm::dvec2> out{pts.front()};
    for (std::size_t i = 1; i + 1 < pts.size(); ++i) {
        const glm::dvec2 a = pts[i] - pts[i - 1], b = pts[i + 1] - pts[i];
        const double la = glm::length(a), lb = glm::length(b);
        const double turn = std::acos(std::clamp(glm::dot(a / la, b / lb), -1.0, 1.0));
        const double cut = std::min({kCorner * std::tan(turn * 0.5), la * 0.45, lb * 0.45});
        if (turn < 0.05 || cut < 0.5) {
            out.push_back(pts[i]);
            continue;
        }
        const glm::dvec2 p0 = pts[i] - a / la * cut, p1 = pts[i] + b / lb * cut;
        for (int k = 0; k <= 4; ++k) {  // a quadratic Bézier through the corner
            const double t = k / 4.0;
            out.push_back((1 - t) * (1 - t) * p0 + 2 * t * (1 - t) * pts[i] + t * t * p1);
        }
    }
    out.push_back(pts.back());
    return out;
}

}  // namespace

bool hasFarmstead(const terrain::Island& island, const std::vector<Neighbourhood>& hoods,
                  const RoadNet& roads, const Farm& f) {
    bool near = false;  // round some town's roads
    for (const RoadNet::Box& b : roads.towns)
        near = near || (!b.empty() && glm::all(glm::greaterThanEqual(f.site, b.lo - kFarmReach)) &&
                        glm::all(glm::lessThanEqual(f.site, b.hi + kFarmReach)));
    if (!near) return false;
    const Region r = regionAt(island, hoods, f.site);
    if (r.hood >= 0 || r.green || distanceToMainRoad(roads, f.site) < 40.0) return false;
    for (std::size_t i = 0; i < roads.roads.size(); ++i) {
        if (!roads.near(i, f.site, kFarmReach)) continue;
        const Road& road = roads.roads[i];
        for (std::size_t k = 1; k < road.pts.size(); ++k)
            if (segmentDistance(f.site, road.pts[k - 1], road.pts[k]) < kFarmReach) return true;
    }
    return false;
}

std::vector<Track> buildTracks(const terrain::Island& island, const std::vector<Neighbourhood>& hoods,
                               const RoadNet& roads) {
    std::vector<Track> out;
    std::set<std::pair<int, int>> seen;  // farms round more than one town's roads: once
    for (const RoadNet::Box& box : roads.towns) {
        if (box.empty()) continue;
        const glm::ivec2 lo(glm::floor((box.lo - kFarmReach) / kFarmPitch) - 1.0), hi(glm::ceil((box.hi + kFarmReach) / kFarmPitch) + 1.0);
        for (int j = lo.y; j <= hi.y; ++j)
            for (int i = lo.x; i <= hi.x; ++i) {
                if (!seen.insert({i, j}).second) continue;
                const Farm f = farm(island.seed(), i, j);
                if (island.shore(f.site) < 0.0 || !hasFarmstead(island, hoods, roads, f)) continue;
                const std::vector<glm::dvec2> targets = nearestRoads(roads, f.site);
                bool done = false;
                for (const bool direct : {false, true})
                    for (std::size_t k = 0; k < targets.size() && !done; ++k) {
                        std::vector<glm::dvec2> pts = route(f, targets[k], direct);
                        endAtRoad(roads, pts);
                        if (pts.size() < 2 || !fits(island, hoods, pts)) continue;
                        Track tr{i, j, rounded(pts)};
                        tr.lo = tr.hi = tr.pts[0];
                        for (const glm::dvec2 p : tr.pts) tr.lo = glm::min(tr.lo, p), tr.hi = glm::max(tr.hi, p);
                        out.push_back(std::move(tr));
                        done = true;
                    }
            }
    }
    return out;
}

double trackDistance(const std::vector<Track>& tracks, glm::dvec2 p, double within) {
    double d = std::numeric_limits<double>::max();
    for (const Track& t : tracks) {
        if (p.x < t.lo.x - within || p.x > t.hi.x + within || p.y < t.lo.y - within || p.y > t.hi.y + within)
            continue;
        for (std::size_t k = 1; k < t.pts.size(); ++k) d = std::min(d, segmentDistance(p, t.pts[k - 1], t.pts[k]));
    }
    return d;
}

}  // namespace town
