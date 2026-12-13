#include "railway.hpp"
#include "route.hpp"
#include "railway_curve.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <unordered_set>

namespace town {

namespace {

constexpr double kTwoPi = 2.0 * std::numbers::pi;

double angleOf(glm::dvec2 d) {
    const double a = std::atan2(d.y, d.x);
    return a < 0.0 ? a + kTwoPi : a;
}

double angleBetween(double a, double b) {
    const double d = std::fmod(std::abs(a - b), kTwoPi);
    return std::min(d, kTwoPi - d);
}

                                                                                       
std::vector<glm::dvec2> resample(const std::vector<glm::dvec2>& loop, double step, double& actual) {
    std::vector<double> arc{0.0};
    for (std::size_t i = 0; i < loop.size(); ++i) arc.push_back(arc.back() + glm::length(loop[(i + 1) % loop.size()] - loop[i]));
    const std::size_t n = std::max<std::size_t>(3, std::size_t(std::round(arc.back() / step)));
    actual = arc.back() / double(n);
    std::vector<glm::dvec2> out;
    out.reserve(n);
    std::size_t k = 0;
    for (std::size_t i = 0; i < n; ++i) {
        const double s = actual * double(i);
        while (k + 2 < arc.size() && arc[k + 1] < s) ++k;
        const double len = arc[k + 1] - arc[k];
        out.push_back(glm::mix(loop[k], loop[(k + 1) % loop.size()], len > 1e-9 ? (s - arc[k]) / len : 0.0));
    }
    return out;
}

                                                                           
template <typename T>
void blur(std::vector<T>& v, int w, int passes) {
    const int n = int(v.size());
    std::vector<T> out(v.size());
    for (int p = 0; p < passes; ++p) {
        T sum{};
        for (int k = -w; k <= w; ++k) sum += v[std::size_t(((k % n) + n) % n)];
        for (int i = 0; i < n; ++i) {
            out[std::size_t(i)] = sum / double(2 * w + 1);
            sum += v[std::size_t((i + w + 1) % n)] - v[std::size_t(((i - w) % n + n) % n)];
        }
        v.swap(out);
    }
}

bool segmentsCross(glm::dvec2 a, glm::dvec2 b, glm::dvec2 c, glm::dvec2 d, double& t) {
    const glm::dvec2 r = b - a, s = d - c;
    const double den = r.x * s.y - r.y * s.x;
    if (std::abs(den) < 1e-12) return false;
    const glm::dvec2 q = c - a;
    t = (q.x * s.y - q.y * s.x) / den;
    const double u = (q.x * r.y - q.y * r.x) / den;
    return t >= 0.0 && t <= 1.0 && u >= 0.0 && u <= 1.0;
}

}              

double Railway::wrap(double s) const {
    const double l = length();
    s = std::fmod(s, l);
    return s < 0.0 ? s + l : s;
}

glm::dvec2 Railway::at(double s) const {
    s = wrap(s);
    const std::size_t i = std::min(pts.size() - 1, std::size_t(s / step));
    return glm::mix(pts[i], pts[next(i)], s / step - double(i));
}

glm::dvec2 Railway::dir(double s) const {
    const std::size_t i = std::min(pts.size() - 1, std::size_t(wrap(s) / step));
    return glm::normalize(pts[next(i)] - pts[i]);
}

glm::dvec2 Railway::normalAt(std::size_t i) const {
    const glm::dvec2 d = glm::normalize(pts[next(i)] - pts[(i + pts.size() - 1) % pts.size()]);
    return {-d.y, d.x};
}

glm::dvec2 Railway::normal(double s) const {
    s = wrap(s);
    const std::size_t i = std::min(pts.size() - 1, std::size_t(s / step));
    return glm::normalize(glm::mix(normalAt(i), normalAt(next(i)), s / step - double(i)));
}

double Railway::heightAt(double s) const {
    s = wrap(s);
    const std::size_t i = std::min(pts.size() - 1, std::size_t(s / step));
    return glm::mix(double(height[i]), double(height[next(i)]), s / step - double(i));
}

const std::vector<std::uint32_t>& Railway::segmentsIn(grid::CellCoord c) const {
    static const std::vector<std::uint32_t> kNone;
    const auto it = index.find(grid::key(c));
    return it == index.end() ? kNone : it->second;
}

double Railway::distance(glm::dvec2 p, double within) const {
    double best = within + 1.0;
    for (const std::uint32_t i : segmentsIn(grid::cellAt(p.x, p.y))) best = std::min(best, segmentDistance(p, pts[i], pts[next(i)]));
    return best;
}

double Railway::arcNear(glm::dvec2 p, double within) const {
    double best = within, arc = -1.0;
    for (const std::uint32_t i : segmentsIn(grid::cellAt(p.x, p.y))) {
        const glm::dvec2 a = pts[i], d = pts[next(i)] - a;
        const double t = std::clamp(glm::dot(p - a, d) / glm::dot(d, d), 0.0, 1.0);
        const double dist = glm::length(a + d * t - p);
        if (dist < best) best = dist, arc = (double(i) + t) * step;
    }
    return arc;
}

terrain::Cut railCut(const Railway& rail) {
    terrain::Cut cut;
    cut.pts = rail.pts;
    cut.half = kRailHalf;
    for (std::size_t i = 0; i < rail.pts.size(); ++i)
        cut.floor.push_back(rail.tunnel[i] ? std::numeric_limits<float>::quiet_NaN() : rail.height[i] - float(kRailFloor));
    cut.widths.assign(rail.pts.size(), float(kRailHalf));
    for (const RailStation& station : rail.stations) {
        const int n = int(rail.pts.size()), mid = int(std::lround(station.s / rail.step));
        const int pieces = int(kPlatform * 0.5 / rail.step) + 1;
        for (int k = -pieces; k <= pieces; ++k)
            cut.widths[std::size_t((mid + k + n) % n)] = float(kPlatformOut + 3.0);
    }
    cut.buildIndex();
    return cut;
}

RailPlatform Railway::platform(const RailStation& station, int side) const {
    const double s = station.s - 2.0 * step;                                              
    const glm::dvec2 centre = at(s), across = normal(s) * double(side);
    const double y = heightAt(s) + kPlatformUp;
    const auto point = [&](double offset) {
        const glm::dvec2 p = centre + across * offset;
        return glm::dvec3(p.x, y, p.y);
    };
    return {point(kPlatformOut - 0.48), point(kPlatformOut - 1.75), glm::normalize(across)};
}

int Railway::mainStation(const std::vector<Town>& towns) const {
    int best = -1;
    for (std::size_t i = 0; i < stations.size(); ++i) {
        const int town = stations[i].town;
        if (town == 0) return int(i);
        if (best < 0 || towns[std::size_t(town)].population > towns[std::size_t(stations[std::size_t(best)].town)].population)
            best = int(i);
    }
    return best;
}

Railway buildRailway(const terrain::Island& island, const std::vector<Neighbourhood>& hoods,
                     const std::vector<Town>& towns, const std::vector<Airfield>& airfields,
                     const RoadNet& roads) {
    Railway rail;
    const glm::dvec2 c = island.mainCentre();
    const auto land = [&](glm::dvec2 p) { return std::max(island.mainShore(p), island.homeShore(p)); };
    const auto clear = [&](glm::dvec2 p, double margin) {
        for (const glm::dvec2 d : {glm::dvec2(0.0), {margin, 0.0}, {-margin, 0.0}, {0.0, margin}, {0.0, -margin}})
            if (hoodAt(island, hoods, p + d).hood >= 0) return false;
        return std::none_of(airfields.begin(), airfields.end(), [&](const Airfield& a) { return a.covers(p, margin); });
    };
    const auto gentle = [&](glm::dvec2 p) {
        double lo = 1e9, hi = -1e9;
        for (const glm::dvec2 d : {glm::dvec2(0.0), {200.0, 0.0}, {-200.0, 0.0}, {0.0, 200.0}, {0.0, -200.0}}) {
            const double h = island.height(p + d);
            lo = std::min(lo, h), hi = std::max(hi, h);
        }
        return lo > 3.0 && hi - lo < 16.0;
    };

                                                                                                
    struct Way {
        glm::dvec2 p{0.0};
        double angle = 0.0;
        int town = -1;
    };
    std::vector<Way> ways;
    for (int k = 0; k < kRailAngles; ++k) {
        const double a = kTwoPi * k / kRailAngles;
        const glm::dvec2 d(std::cos(a), std::sin(a));
        double coast = -1.0;
        const double reach = std::max(50000.0, std::ceil(island.mainlandRadius() * 1.6 / 200.0) * 200.0);
        for (double r = reach; r > 2000.0 && coast < 0.0; r -= 200.0)
            if (land(c + d * r) > 0.0) coast = r;
        for (const double in : {1.0, 1.7, 2.7, 4.0}) {
            const glm::dvec2 p = c + d * (coast - kRailInland * in);
            if (coast > 0.0 && land(p) > 600.0 && gentle(p) && clear(p, 300.0)) {
                ways.push_back({p, a, -1});
                break;
            }
        }
    }
    if (ways.size() < 4) return rail;
    for (std::size_t t = 0; t < towns.size(); ++t) {
        const Town& town = towns[t];
        if (town.far || town.village) continue;
        const double ta = angleOf(town.centre - c);
        const auto near = std::min_element(ways.begin(), ways.end(), [&](const Way& x, const Way& y) {
            return (x.town >= 0) < (y.town >= 0) ||
                   ((x.town >= 0) == (y.town >= 0) && angleBetween(x.angle, ta) < angleBetween(y.angle, ta));
        });
        if (near->town >= 0 || glm::length(near->p - town.centre) > (t == 0 ? 2.0 * kRailDetour : kRailDetour)) continue;
        const glm::dvec2 d = glm::normalize(near->p - town.centre);
        for (double r = 300.0; r < 8000.0; r += 100.0) {
            const glm::dvec2 q = town.centre + d * r;
            if (!clear(q, 250.0) || land(q) < 300.0) continue;
            const double qa = angleOf(q - c);
            std::erase_if(ways, [&](const Way& w) { return w.town < 0 && angleBetween(w.angle, qa) < 1.3 * kTwoPi / kRailAngles; });
            ways.push_back({q, qa, int(t)});
            break;
        }
    }
    std::sort(ways.begin(), ways.end(), [](const Way& a, const Way& b) { return a.angle < b.angle; });

                                                                                         
    std::unordered_set<std::uint64_t> roadCells;
    const auto roadCell = [](glm::dvec2 p) { return grid::pack(int(std::floor(p.x / kRoutePitch)), int(std::floor(p.y / kRoutePitch))); };
    for (const Road& r : roads.roads)
        if (r.hood < 0)
            for (std::size_t k = 1; k < r.pts.size(); ++k)
                for (double f = 0.0; f <= 1.0; f += 0.25 / std::max(1.0, glm::length(r.pts[k] - r.pts[k - 1]) / 40.0))
                    roadCells.insert(roadCell(glm::mix(r.pts[k - 1], r.pts[k], f)));
    const auto penalty = [&](glm::dvec2 p) {
        double e = hoodAt(island, hoods, p).hood >= 0 ? 30.0 : 0.0;
        if (roadCells.contains(roadCell(p))) e += 2.0;
        for (const Airfield& a : airfields) e += a.covers(p, 150.0) ? 60.0 : 0.0;
        return e;
    };
                                                                                             
                                                                               
    std::vector<glm::dvec2> line;
    const std::size_t count = ways.size();
    for (std::size_t i = 0; i < count;) {
        std::vector<glm::dvec2> r;
        std::size_t to = i + 1;
        for (std::size_t k = i + 1; k <= i + 3; ++k) {                                               
            r = routeOverLand(island, ways[i].p, ways[k % count].p, penalty, kRailRouteSlope);
            to = k;
            if (r.size() >= 2 || ways[k % count].town >= 0 || k % count == 0) break;
        }
        if (r.size() < 2) {
            to = i + 1;
            r = routeOverLand(island, ways[i].p, ways[to % count].p, penalty);
            if (r.size() < 2) r = {ways[i].p, ways[to % count].p};
        }
        line.insert(line.end(), r.begin(), r.end() - 1);
        i = to;
    }

                                                                       
    double fine = 10.0;
    std::vector<glm::dvec2> smooth = resample(line, fine, fine);
    blur(smooth, 20, 10);
    rail_detail::smoothTightCurves(smooth, fine);
    rail.pts = resample(smooth, kRailStep, rail.step);
    const std::size_t n = rail.pts.size();
    for (std::size_t i = 0; i < n; ++i) {
        const glm::dvec2 a = rail.pts[i], b = rail.pts[rail.next(i)];
        const glm::dvec2 lo = glm::min(a, b) - kRailIndexReach, hi = glm::max(a, b) + kRailIndexReach;
        const grid::CellCoord c0 = grid::cellAt(lo.x, lo.y), c1 = grid::cellAt(hi.x, hi.y);
        for (int z = c0.z; z <= c1.z; ++z)
            for (int x = c0.x; x <= c1.x; ++x) rail.index[grid::key({x, z})].push_back(std::uint32_t(i));
    }

                                                         
    for (const Way& w : ways) {
        if (w.town < 0) continue;
        std::size_t best = 0;
        for (std::size_t i = 1; i < n; ++i)
            if (glm::length(rail.pts[i] - w.p) < glm::length(rail.pts[best] - w.p)) best = i;
        const glm::dvec2 d = rail.dir(double(best) * rail.step), toTown = towns[std::size_t(w.town)].centre - rail.pts[best];
        rail.stations.push_back({double(best) * rail.step, w.town, glm::dot(toTown, glm::dvec2(-d.y, d.x)) >= 0.0 ? 1 : -1});
    }
                                                                                                    
    for (std::size_t t = 1; t < towns.size(); ++t) {
        if (!towns[t].village || towns[t].far) continue;
        std::size_t best = 0;
        for (std::size_t i = 1; i < n; ++i)
            if (glm::length(rail.pts[i] - towns[t].centre) < glm::length(rail.pts[best] - towns[t].centre)) best = i;
        const double s = double(best) * rail.step;
        if (glm::length(rail.pts[best] - towns[t].centre) > kRailVillage) continue;
        if (std::any_of(rail.stations.begin(), rail.stations.end(), [&](const RailStation& o) {
                const double d = std::abs(o.s - s);
                return std::min(d, rail.length() - d) < kRailApart;
            }))
            continue;
        const glm::dvec2 d = rail.dir(s), toTown = towns[t].centre - rail.pts[best];
        rail.stations.push_back({s, int(t), glm::dot(toTown, glm::dvec2(-d.y, d.x)) >= 0.0 ? 1 : -1});
    }
    std::sort(rail.stations.begin(), rail.stations.end(), [](const RailStation& a, const RailStation& b) { return a.s < b.s; });

                                                                                           
                                                                                             
    std::vector<double> base(n, -1e9), g(n);
    std::vector<std::uint8_t> forced(n, 0), overRoad(n, 0);
    rail.ground.resize(n);
    for (std::size_t i = 0; i < n; ++i) {
        const double h = island.ground(rail.pts[i]);
        rail.ground[i] = float(h);
        if (h < 1.0) base[i] = 7.0, forced[i] = 1;
        if (const auto water = island.inlandWaterLevel(rail.pts[i]))
            base[i] = std::max(base[i], *water + 5.0), forced[i] = 1;
    }
    for (std::size_t r = 0; r < roads.roads.size(); ++r) {
        const Road& road = roads.roads[r];
        for (std::size_t k = 1; k < road.pts.size(); ++k) {
            const glm::dvec2 a = road.pts[k - 1], b = road.pts[k];
            std::vector<std::uint32_t> near;                                                               
            const int steps = int(std::ceil(glm::length(b - a) / 100.0));
            for (int q = 0; q <= steps; ++q) {
                const glm::dvec2 p = glm::mix(a, b, double(q) / std::max(steps, 1));
                const auto& in = rail.segmentsIn(grid::cellAt(p.x, p.y));
                near.insert(near.end(), in.begin(), in.end());
            }
            std::sort(near.begin(), near.end());
            near.erase(std::unique(near.begin(), near.end()), near.end());
            for (const std::uint32_t i : near) {
                double t = 0.0;
                if (!segmentsCross(rail.pts[i], rail.pts[rail.next(i)], a, b, t)) continue;
                const glm::dvec2 x = glm::mix(rail.pts[i], rail.pts[rail.next(i)], t);
                const double top = surfaceHeight(island, roads, int(r), x) + kRailClear;
                const glm::dvec2 rd = glm::normalize(b - a), ld = rail.dir(double(i) * rail.step);
                const double sinA = std::max(0.3, std::abs(rd.x * ld.y - rd.y * ld.x));
                const int reach = int(std::ceil((road.halfCorridor() / sinA + 10.0) / rail.step));
                for (int j = -reach; j <= reach + 1; ++j) {
                    const std::size_t q = std::size_t((int(i) + j + int(n)) % int(n));
                    base[q] = std::max(base[q], top), forced[q] = 1, overRoad[q] = 1;
                }
            }
        }
    }
    const double drop = kRailGrade * rail.step;
    const auto envelope = [&](std::vector<double>& v, double sign) {                                            
        for (int round = 0; round < 2; ++round) {
            for (std::size_t i = 0; i < n; ++i) v[i] = sign * std::max(sign * v[i], sign * v[(i + n - 1) % n] - drop);
            for (std::size_t i = n; i-- > 0;) v[i] = sign * std::max(sign * v[i], sign * v[rail.next(i)] - drop);
        }
    };
                                                                                              
                                                                                                     
    std::vector<double> target(rail.ground.begin(), rail.ground.end());
    for (double& h : target) h = std::max(h, 0.0) + kRailBank;
    blur(target, 10, 3);
    std::vector<double> fwd = target, back = target;
    for (int round = 0; round < 2; ++round) {
        for (std::size_t i = 0; i < n; ++i) {
            const double p = fwd[(i + n - 1) % n];
            fwd[i] = std::clamp(target[i], p - drop, p + drop);
        }
        for (std::size_t i = n; i-- > 0;) {
            const double p = back[rail.next(i)];
            back[i] = std::clamp(target[i], p - drop, p + drop);
        }
    }
    for (std::size_t i = 0; i < n; ++i) g[i] = std::max(0.5 * (fwd[i] + back[i]), base[i]);
    envelope(g, 1.0);
    const int half = int(std::ceil((kPlatform * 0.5 + 40.0) / rail.step));
    for (int round = 0; round < 3; ++round) {                                                              
        for (const RailStation& st : rail.stations) {
            const int i0 = int(std::lround(st.s / rail.step));
            double top = -1e9;
            for (int j = -half; j <= half; ++j) top = std::max(top, g[std::size_t((i0 + j + int(n)) % int(n))]);
            for (int j = -half; j <= half; ++j) g[std::size_t((i0 + j + int(n)) % int(n))] = top;
        }
        envelope(g, 1.0);
    }
    rail.height.assign(g.begin(), g.end());
    rail.tunnel.assign(n, 0);
    for (std::size_t i = 0; i < n; ++i) rail.tunnel[i] = rail.ground[i] - rail.height[i] > kRailDeepest;
    for (std::size_t i = 0; i < n; ++i)                                                     
        if (!rail.tunnel[i] && rail.tunnel[(i + n - 1) % n] && (rail.tunnel[rail.next(i)] || rail.tunnel[(i + 2) % n])) rail.tunnel[i] = 1;
    rail.bridge.assign(n, 0);
    for (std::size_t i = 0; i < n; ++i) {
        const std::size_t j = rail.next(i);
        rail.bridge[i] = forced[i] || forced[j] || rail.height[i] - rail.ground[i] > kRailBridge || rail.height[j] - rail.ground[j] > kRailBridge;
        if (overRoad[i]) rail.bridge[i] = 2;
    }
    for (std::size_t i = 0; i < n; ++i)                                                   
        if (!rail.bridge[i] && rail.bridge[(i + n - 1) % n] && (rail.bridge[rail.next(i)] || rail.bridge[(i + 2) % n])) rail.bridge[i] = 1;
    return rail;
}
}                   
