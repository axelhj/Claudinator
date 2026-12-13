#include "route.hpp"

#include "rng.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <queue>

namespace town {
namespace {

constexpr double kTolerance = 70.0;  // m the simplified road may stray from the grid path
constexpr double kMinRadius = 90.0;  // m: corners that can't be rounded this wide go, where clear
constexpr double kMinShore = 60.0;   // m inland, the grid nodes
constexpr double kRoughSlope = 0.22;  // within 40 m of a node
constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();

struct Grid {
    const terrain::Island& island;
    const std::function<double(glm::dvec2)>& penalty;
    glm::dvec2 lo{0.0};
    int nx = 0, ny = 0;
    std::vector<double> height, extra;  // NaN until sampled; height NaN after: not passable
    std::vector<bool> sampled;

    glm::dvec2 at(int i) const { return lo + glm::dvec2(i % nx, i / nx) * kRoutePitch; }
    int nearest(glm::dvec2 p) const {
        const glm::ivec2 c = glm::clamp(glm::ivec2(glm::round((p - lo) / kRoutePitch)), glm::ivec2(0), glm::ivec2(nx - 1, ny - 1));
        return c.y * nx + c.x;
    }
    void sample(int i) {
        if (sampled[std::size_t(i)]) return;
        sampled[std::size_t(i)] = true;
        const glm::dvec2 p = at(i);
        const terrain::Sample s = island.sample(p);
        if (s.shore <= kMinShore) return;
        for (const glm::dvec2 d : {glm::dvec2(40, 0), glm::dvec2(-40, 0), glm::dvec2(0, 40), glm::dvec2(0, -40)})
            if (std::abs(island.height(p + d) - s.height) > 40.0 * kRoughSlope)
                return;  // a cliff or a rough slope near: a road there would lean steeply
        height[std::size_t(i)] = s.height;
        const double wet = island.reservesWater(p, 26.0) ? 5.0 : 0.0;
        extra[std::size_t(i)] = penalty(p) + wet + 3.0 * s.weight[std::size_t(terrain::Landscape::Mountains)];
    }
};

// Dry and gentle from a to b (samples every 20 m).
bool clear(const terrain::Island& island, glm::dvec2 a, glm::dvec2 b) {
    const double len = glm::length(b - a);
    const int n = std::max(1, int(std::ceil(len / 20.0)));
    double last = island.height(a);
    for (int k = 1; k <= n; ++k) {
        const terrain::Sample s = island.sample(glm::mix(a, b, double(k) / n));
        if (s.shore < 25.0 || std::abs(s.height - last) > 20.0 * 0.15) return false;
        last = s.height;
    }
    return true;
}

// Douglas-Peucker, also splitting where a straight run would leave dry, gentle ground.
void simplify(const terrain::Island& island, const std::vector<glm::dvec2>& p, std::size_t i, std::size_t j,
              std::vector<glm::dvec2>& out) {
    if (j <= i + 1) {
        out.push_back(p[j]);
        return;
    }
    double worst = -1.0;
    std::size_t k = i + 1;
    const glm::dvec2 d = p[j] - p[i];
    const double len = std::max(glm::length(d), 1e-9);
    for (std::size_t m = i + 1; m < j; ++m) {
        const glm::dvec2 q = p[m] - p[i];
        const double off = std::abs(q.x * d.y - q.y * d.x) / len;
        if (off > worst) worst = off, k = m;
    }
    if (worst <= kTolerance && clear(island, p[i], p[j])) {
        out.push_back(p[j]);
        return;
    }
    simplify(island, p, i, k, out);
    simplify(island, p, k, j, out);
}

// Corners rounded (a quadratic Bézier each), each cut back by half till its arc keeps to dry,
// gentle ground; else left sharp.
std::vector<glm::dvec2> rounded(const terrain::Island& island, const std::vector<glm::dvec2>& pts) {
    std::vector<glm::dvec2> out{pts.front()};
    for (std::size_t i = 1; i + 1 < pts.size(); ++i) {
        const glm::dvec2 a = pts[i] - pts[i - 1], b = pts[i + 1] - pts[i];
        const double la = glm::length(a), lb = glm::length(b);
        const double turn = std::acos(std::clamp(glm::dot(a / la, b / lb), -1.0, 1.0));
        double cut = std::min({kRouteCorner * std::tan(turn * 0.5), la * 0.4, lb * 0.4});
        const int steps = std::clamp(int(turn / 0.2), 2, 8);
        std::vector<glm::dvec2> arc;
        for (; turn >= 0.05 && cut >= 2.0 && arc.empty(); cut *= 0.5) {
            const glm::dvec2 p0 = pts[i] - a / la * cut, p1 = pts[i] + b / lb * cut;
            for (int k = 0; k <= steps; ++k) {
                const double t = double(k) / steps;
                arc.push_back((1 - t) * (1 - t) * p0 + 2 * t * (1 - t) * pts[i] + t * t * p1);
            }
            for (std::size_t k = 1; k < arc.size() && !arc.empty(); ++k)
                if (!clear(island, arc[k - 1], arc[k])) arc.clear();
        }
        if (arc.empty()) arc.push_back(pts[i]);
        out.insert(out.end(), arc.begin(), arc.end());
    }
    out.push_back(pts.back());
    return out;
}

// Each run long enough bends to alternate sides (route.hpp: Wind), a bend kept only where it
// lies outside the neighbourhoods and the ground to it, and from it to the run's end, is clear.
std::vector<glm::dvec2> meander(const terrain::Island& island, const std::vector<glm::dvec2>& pts, Wind wind,
                                const std::function<double(glm::dvec2)>& penalty) {
    std::vector<glm::dvec2> out{pts.front()};
    for (std::size_t i = 1; i < pts.size(); ++i) {
        const glm::dvec2 a = pts[i - 1], b = pts[i];
        const double len = glm::length(b - a);
        const int m = int(len / wind.wave);
        if (m >= 2) {
            Rng r(rng::hash(island.seed(), 0x3EA, std::int64_t(a.x), std::int64_t(a.y), std::int64_t(b.x)));
            const glm::dvec2 d = (b - a) / len, n(-d.y, d.x);
            double side = r.chance(0.5f) ? 1.0 : -1.0;
            glm::dvec2 prev = a;
            for (int k = 1; k < m; ++k) {
                const double t = (k + r.uniform(-0.2f, 0.2f)) / m;
                const glm::dvec2 q = a + d * (len * t) + n * (side * wind.amp * r.uniform(0.5f, 1.0f));
                if (r.chance(0.85f)) side = -side;
                if (penalty(q) > 0.0 || !clear(island, prev, q) || !clear(island, q, b)) continue;
                out.push_back(q), prev = q;
            }
        }
        out.push_back(b);
    }
    return out;
}

}  // namespace

std::vector<glm::dvec2> routeOverLand(const terrain::Island& island, glm::dvec2 a, glm::dvec2 b,
                                      const std::function<double(glm::dvec2)>& penalty, double maxSlope, Wind wind) {
    Grid g{island, penalty, {}, 0, 0, {}, {}, {}};
    g.lo = glm::min(a, b) - kRouteMargin;
    const glm::dvec2 hi = glm::max(a, b) + kRouteMargin;
    g.nx = int(std::ceil((hi.x - g.lo.x) / kRoutePitch)) + 1;
    g.ny = int(std::ceil((hi.y - g.lo.y) / kRoutePitch)) + 1;
    const std::size_t n = std::size_t(g.nx) * std::size_t(g.ny);
    g.height.assign(n, kNaN), g.extra.assign(n, 0.0), g.sampled.assign(n, false);
    const int start = g.nearest(a), goal = g.nearest(b);
    for (const int e : {start, goal}) {  // the ends may lie on a beach: always passable
        g.sampled[std::size_t(e)] = true;
        g.height[std::size_t(e)] = island.height(g.at(e)), g.extra[std::size_t(e)] = 0.0;
    }

    std::vector<double> cost(n, std::numeric_limits<double>::max());
    std::vector<int> from(n, -1);
    using Open = std::pair<double, int>;
    std::priority_queue<Open, std::vector<Open>, std::greater<>> open;
    const glm::dvec2 end = g.at(goal);
    cost[std::size_t(start)] = 0.0;
    open.push({glm::length(end - g.at(start)), start});
    while (!open.empty()) {
        const auto [f, i] = open.top();
        open.pop();
        if (i == goal) break;
        const glm::dvec2 p = g.at(i);
        if (f - glm::length(end - p) > cost[std::size_t(i)] + 1e-6) continue;  // stale
        const int x = i % g.nx, y = i / g.nx;
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx) {
                if ((dx == 0 && dy == 0) || x + dx < 0 || y + dy < 0 || x + dx >= g.nx || y + dy >= g.ny) continue;
                const int j = (y + dy) * g.nx + x + dx;
                g.sample(j);
                const double hj = g.height[std::size_t(j)];
                if (std::isnan(hj)) continue;
                const double len = kRoutePitch * ((dx != 0 && dy != 0) ? std::sqrt(2.0) : 1.0);
                const double slope = std::abs(hj - g.height[std::size_t(i)]) / len;
                if (slope > maxSlope) continue;
                const double c = cost[std::size_t(i)] +
                                 len * (1.0 + (slope / (0.64 * maxSlope)) * (slope / (0.64 * maxSlope)) +
                                        0.5 * (g.extra[std::size_t(i)] + g.extra[std::size_t(j)]));
                if (c >= cost[std::size_t(j)]) continue;
                cost[std::size_t(j)] = c, from[std::size_t(j)] = i;
                open.push({c + glm::length(end - g.at(j)), j});
            }
    }
    if (from[std::size_t(goal)] < 0 && goal != start) return {};

    std::vector<glm::dvec2> path;
    for (int i = goal; i >= 0; i = from[std::size_t(i)]) path.push_back(g.at(i));
    std::reverse(path.begin(), path.end());
    path.front() = a, path.back() = b;
    std::vector<glm::dvec2> out{path.front()};
    simplify(island, path, 0, path.size() - 1, out);
    // Corners too tight for kMinRadius (between short runs) are dropped where the straight
    // line past them stays dry and gentle, the tightest first.
    for (bool changed = true; changed && out.size() > 2;) {
        changed = false;
        double worst = 0.0;
        std::size_t drop = 0;
        for (std::size_t i = 1; i + 1 < out.size(); ++i) {
            const glm::dvec2 a = out[i] - out[i - 1], b = out[i + 1] - out[i];
            const double la = glm::length(a), lb = glm::length(b);
            const double turn = std::acos(std::clamp(glm::dot(a / la, b / lb), -1.0, 1.0));
            const double need = kMinRadius * std::tan(turn * 0.5) / (0.4 * std::min(la, lb));
            if (need > 1.0 && need > worst && clear(island, out[i - 1], out[i + 1])) worst = need, drop = i;
        }
        if (drop > 0) out.erase(out.begin() + std::ptrdiff_t(drop)), changed = true;
    }
    if (wind.amp > 0.0) out = meander(island, out, wind, penalty);
    return rounded(island, out);
}

}  // namespace town
