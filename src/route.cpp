#include "route.hpp"

#include "rng.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <queue>

namespace town {
namespace {

constexpr double kTolerance = 70.0;                                                       
constexpr double kMinRadius = 90.0;                                                               
constexpr double kMinShore = 60.0;                              
constexpr double kRoughSlope = 0.22;                          
constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();

struct Grid {
    const terrain::Island& island;
    const std::function<double(glm::dvec2)>& penalty;
    glm::dvec2 lo{0.0};
    int nx = 0, ny = 0;
    std::vector<double> height, extra;                                                      
    std::vector<bool> sampled;

    glm::dvec2 at(int i) const { return lo + glm::dvec2(i % nx, i / nx) * kRoutePitch; }
    int nearest(glm::dvec2 p) const {
        const glm::ivec2 c = glm::clamp(glm::ivec2(glm::round((p - lo) / kRoutePitch)), glm::ivec2(0), glm::ivec2(nx - 1, ny - 1));
        return c.y * nx + c.x;
    }
    bool gentle(int i) const {
        const glm::dvec2 p = at(i);
        for (const glm::dvec2 d : {glm::dvec2(40, 0), {-40, 0}, {0, 40}, {0, -40}})
            if (std::abs(island.height(p + d) - height[std::size_t(i)]) > 40.0 * kRoughSlope) return false;
        return true;
    }
    void sample(int i) {
        if (sampled[std::size_t(i)]) return;
        sampled[std::size_t(i)] = true;
        const glm::dvec2 p = at(i);
        const terrain::Sample s = island.sample(p);
        if (s.shore <= kMinShore) return;
        height[std::size_t(i)] = s.height;
        const double wet = island.reservesWater(p, 26.0) ? 5.0 : 0.0;
        extra[std::size_t(i)] = penalty(p) + wet + 3.0 * s.weight[std::size_t(terrain::Landscape::Mountains)];
    }
};

                                                   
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

                                                                                              
                                  
struct Corner {
    double turn = 0., cut = 0., tangent = 0.;
    bool circular = false;
};

std::vector<glm::dvec2> tangentArc(glm::dvec2 pivot, glm::dvec2 a, glm::dvec2 b, double turn, double r) {
    const double la = glm::length(a), lb = glm::length(b), tangent = std::tan(.5 * turn);
    const double sign = a.x * b.y > a.y * b.x ? 1. : -1.;
    const auto start = pivot - (r * tangent / la) * a;
    const auto radial = glm::dvec2(a.y, -a.x) * (sign * r / la);
    const int count = std::max(2, int(turn * r / 5.6));
    std::vector<glm::dvec2> circle{start};
    for (int k = 1; k < count; ++k) {
        const double theta = sign * turn * k / count;
        circle.push_back(start + radial * (std::cos(theta) - 1.)
                         + glm::dvec2(-radial.y, radial.x) * std::sin(theta));
    }
    circle.push_back(pivot + (r * tangent / lb) * b);
    return circle;
}

std::vector<glm::dvec2> rounded(const terrain::Island& island, const std::vector<glm::dvec2>& pts, double radius) {
    std::vector<Corner> bends(pts.size());
    for (std::size_t i = 1; i + 1 < pts.size(); ++i) {
        const auto a = pts[i] - pts[i - 1], b = pts[i + 1] - pts[i];
        const double la = glm::length(a), lb = glm::length(b);
        if (std::min(la, lb) < 1e-6) continue;
        Corner& c = bends[i];
        c.turn = std::acos(std::clamp(glm::dot(a / la, b / lb), -1.0, 1.0));
        c.tangent = std::tan(c.turn * .5);
        c.cut = std::min({kRouteCorner * c.tangent, la * .4, lb * .4});
        // A quadratic reaches its smallest radius halfway through the bend.
        c.circular = c.turn > .05 && c.turn < 3.14 && c.cut * std::cos(.5 * c.turn) < radius * c.tangent;
    }
    std::vector<glm::dvec2> out{pts.front()};
    for (std::size_t i = 1; i + 1 < pts.size(); ++i) {
        const auto a = pts[i] - pts[i - 1], b = pts[i + 1] - pts[i];
        const double la = glm::length(a), lb = glm::length(b);
        const auto& c = bends[i];
        const double turn = c.turn;
        double cut = c.cut;
        if (c.circular) {
            // Share the straight between bends in proportion to tangent demand.
            // Retain a connector longer than the town linker’s 5 m merge distance.
            const auto room = [&](double length, const Corner& other) {
                return other.circular ? (length - 6.) / (c.tangent + other.tangent)
                                      : (length - 6. - other.cut) / c.tangent;
            };
            const double r = std::min({radius, room(la, bends[i - 1]), room(lb, bends[i + 1])});
            if (r > 0.) cut = std::min(cut, r * c.tangent);
            if (r >= 16.) {
                const auto circle = tangentArc(pts[i], a, b, turn, r);
                if (std::adjacent_find(circle.begin(), circle.end(), [&](auto p, auto q) {
                        return !clear(island, p, q);
                    }) == circle.end()) {
                    out.insert(out.end(), circle.begin(), circle.end());
                    continue;
                }
            }
        }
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

}              

// Snapping a routed motorway to a town can create a new corner after
// rounding. Borrow a short run of nearly straight samples for its tangent.
void fitMotorwayEnds(std::vector<glm::dvec2>& path, const terrain::Island& island, double width,
                     const std::function<bool(glm::dvec2, glm::dvec2)>& allowed) {
    const auto fit = [&] {
        if (path.size() < 4) return;
        const auto start = path[0];
        // A town street may reach past several samples of a rounded bend.
        // Look through the entire reversal before picking the splice. An
        // intermediate chord can cross a river even when the final one is dry.
        std::size_t join = 1;
        for (std::size_t i = 1; i + 2 < path.size(); ++i) {
            const auto in = path[i] - start, out = path[i + 1] - path[i];
            const double length = glm::length(in), next = glm::distance(start, path[i + 1]);
            const bool backwards = glm::dot(in, out) < -.5 * length * glm::length(out);
            if (next >= length && !backwards) break;
            if (next > 2. * kRoutePitch && (i > 1 || next >= length)) break;
            if (next > 5. && allowed(start, path[i + 1]) && clear(island, start, path[i + 1])) join = i + 1;
        }
        path.erase(path.begin() + 1, path.begin() + std::ptrdiff_t(join));
        const auto pivot = path[1];
        const auto a = pivot - start, b = path[2] - pivot;
        const double la = glm::length(a), lb = glm::length(b);
        if (std::min(la, lb) < 1e-6) return;
        const double angle = std::acos(std::clamp(glm::dot(a / la, b / lb), -1., 1.));
        if ((join == 1 || angle < .25) && .5 * width * std::tan(.5 * angle) <= .45 * std::min(la, lb)) return;
        std::size_t end = 2;
        while (end + 2 < path.size() && glm::distance(path[end], pivot) < 2. * width) {
            const auto next = path[end + 1] - pivot;
            const double len = glm::length(next);
            if (len > 3. * width || len < 1e-6 || glm::dot(next / len, b / lb) < .98) break;
            ++end;
        }
        const auto outgoing = path[end] - pivot;
        const double run = glm::length(outgoing);
        const double sweep = std::acos(std::clamp(glm::dot(a / la, outgoing / run), -1., 1.));
        if (sweep < .05) return;
        const double tangent = std::tan(sweep * .5);
        // The last borrowed sample can itself be the tangent point.
        const double radius = std::min({kHighwayWind.bendRadius, (la - 6.) / tangent, run / tangent});
        if (radius < width * .7) return;
        auto curve = tangentArc(pivot, a, outgoing, sweep, radius);
        curve.insert(curve.begin(), start);
        if (glm::distance(curve.back(), path[end]) < 5.) curve.back() = path[end];
        else curve.push_back(path[end]);
        for (std::size_t k = 1; k < curve.size(); ++k)
            if (!allowed(curve[k - 1], curve[k]) || !clear(island, curve[k - 1], curve[k])) return;
        path.erase(path.begin() + 1, path.begin() + std::ptrdiff_t(end));
        path.insert(path.begin() + 1, curve.begin() + 1, curve.end() - 1);
    };
    fit();
    std::reverse(path.begin(), path.end());
    fit();
    std::reverse(path.begin(), path.end());
}

std::vector<glm::dvec2> routeOverLand(const terrain::Island& island, glm::dvec2 a, glm::dvec2 b,
                                      const std::function<double(glm::dvec2)>& penalty, double maxSlope, Wind wind, double margin) {
    Grid g{island, penalty, {}, 0, 0, {}, {}, {}};
    g.lo = glm::min(a, b) - margin;
    const glm::dvec2 hi = glm::max(a, b) + margin;
    g.nx = int(std::ceil((hi.x - g.lo.x) / kRoutePitch)) + 1;
    g.ny = int(std::ceil((hi.y - g.lo.y) / kRoutePitch)) + 1;
    const std::size_t n = std::size_t(g.nx) * std::size_t(g.ny);
    g.height.assign(n, kNaN), g.extra.assign(n, 0.0), g.sampled.assign(n, false);
    const int start = g.nearest(a), goal = g.nearest(b);
    if (start == goal) return clear(island, a, b) ? std::vector<glm::dvec2>{a, b} : std::vector<glm::dvec2>{};
    for (const int e : {start, goal}) {                                                 
        g.sampled[std::size_t(e)] = true;
        g.height[std::size_t(e)] = island.height(g.at(e)), g.extra[std::size_t(e)] = 0.0;
    }



    std::vector<bool> validated(n);
    validated[std::size_t(start)] = validated[std::size_t(goal)] = true;
    const auto search = [&](bool validateFrontier) -> std::vector<int> {
        std::vector<double> cost(n, std::numeric_limits<double>::max());
        std::vector<int> from(n, -1);
        using Open = std::pair<double, int>;
        std::priority_queue<Open, std::vector<Open>, std::greater<>> open;


        const auto remaining = [&](int i) {
            const int dx = std::abs(i % g.nx - goal % g.nx), dy = std::abs(i / g.nx - goal / g.nx);
            return kRoutePitch * (std::max(dx, dy) + (std::sqrt(2.0) - 1.0) * std::min(dx, dy));
        };
        cost[std::size_t(start)] = 0.0;
        open.push({remaining(start), start});
        while (!open.empty()) {
            const auto [f, i] = open.top();
            open.pop();
            if (i == goal) break;
            if (f - remaining(i) > cost[std::size_t(i)] + 1e-6) continue;
            const int x = i % g.nx, y = i / g.nx;
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx) {
                    if ((dx == 0 && dy == 0) || x + dx < 0 || y + dy < 0 || x + dx >= g.nx || y + dy >= g.ny) continue;
                    const int j = (y + dy) * g.nx + x + dx;
                    g.sample(j);
                    if (validateFrontier && !validated[std::size_t(j)] && !std::isnan(g.height[std::size_t(j)])) {
                        validated[std::size_t(j)] = true;
                        if (!g.gentle(j)) g.height[std::size_t(j)] = kNaN;
                    }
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
                    open.push({c + remaining(j), j});
                }
        }
        if (from[std::size_t(goal)] < 0 && goal != start) return {};

        std::vector<int> path;
        for (int i = goal; i >= 0; i = from[std::size_t(i)]) path.push_back(i);
        std::reverse(path.begin(), path.end());
        return path;
    };
    auto nodes = search(false);


    for (int attempt = 0; !nodes.empty(); ++attempt) {
        bool retry = false;
        for (const int node : nodes) {
            if (validated[std::size_t(node)]) continue;
            validated[std::size_t(node)] = true;
            if (!g.gentle(node)) g.height[std::size_t(node)] = kNaN, retry = true;
        }
        if (!retry) break;
        nodes = search(attempt >= 4);
    }
    if (nodes.empty()) return {};
    std::vector<glm::dvec2> path;
    path.reserve(nodes.size());
    for (int node : nodes) path.push_back(g.at(node));
    path.front() = a, path.back() = b;
    std::vector<glm::dvec2> out{path.front()};
    simplify(island, path, 0, path.size() - 1, out);
                                                                                           
                                                               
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
    return rounded(island, out, wind.bendRadius);
}

}                   
