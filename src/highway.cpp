                                                                                               
                                                                         
#include "roads.hpp"

#include <algorithm>
#include <cmath>

namespace town {
namespace {

constexpr double kFootMargin = 20.0;                                                             
constexpr double kUnderClear = 14.0;                                                       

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

                                                                                                
                                                                                            
Candidate evaluate(const RoadNet& net, std::size_t ri) {
    const Road& r = net.roads[ri];
    const std::vector<double> at = arcs(r);
    const double len = at.back();
    std::vector<double> fixed{0.0, len};                                                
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
            bool others = false;                                                       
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

}              

double roadHeight(const terrain::Island& island, glm::dvec2 p) {
    double h = island.groundBeforeRoadCuts(p);
    for (const glm::dvec2 d : {glm::dvec2(4, 0), glm::dvec2(-4, 0), glm::dvec2(0, 4), glm::dvec2(0, -4)})
        h = std::max(h, island.groundBeforeRoadCuts(p + d));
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
    if (road >= 0 && net.roads[std::size_t(road)].grade)
        return net.roads[std::size_t(road)].gradeAt(arcLength(net.roads[std::size_t(road)], p));
    const double ground = roadHeight(island, p);
    if (road<0) return ground;
    double arc=-1.;
    for (const Viaduct& v : net.viaducts) {
        if (v.road != std::size_t(road)) continue;
        if (arc<0.) arc=arcLength(net.roads[v.road], p);
        if (v.over(arc)) return v.top(arc, ground);
    }
    return ground;
}

void finishHighway(RoadNet& net) {
    for (Viaduct& v : net.viaducts) {
        const Road& r = net.roads[v.road];
        const std::vector<double> at = arcs(r);
        for (std::size_t k = 0; k < r.pts.size(); ++k)
            for (std::size_t j = 0; j < net.roads.size(); ++j)
                if (j != v.road && std::find(net.roads[j].pts.begin(), net.roads[j].pts.end(), r.pts[k]) != net.roads[j].pts.end()) {
                    v.junctions.push_back(at[k]);
                    break;
                }
                                                                                                 
        const auto clear = [&](double s) {
            const glm::dvec2 c = pointAt(r, at, s), a = glm::normalize(pointAt(r, at, s + 1.0) - pointAt(r, at, s - 1.0));
            const glm::dvec2 n(-a.y, a.x);
            for (const double off : kPierColumns) {
                const glm::dvec2 p = c + n * off;
                for (std::size_t j = 0; j < net.roads.size(); ++j) {
                    if (j == v.road) continue;
                    const Road& o = net.roads[j];
                    for (std::size_t k = 1; k < o.pts.size(); ++k)
                        if (segmentDistance(p, o.pts[k - 1], o.pts[k]) < o.halfCorridor() + kColumnRadius + 1.0) return false;
                }
            }
            return true;
        };
        const bool elevated = v.river && !v.pylons.empty();
        const double from = elevated ? v.s0 + .22 * v.ramp : v.a0;
        const double to = elevated ? v.s1 - .22 * v.ramp : v.a1;
        const int spans = std::max(1, int(std::lround((to - from) / (v.bridge ? kBridgePier : kPierSpacing))));
        const double step = (to - from) / spans;
        for (int i = 1; i < spans; ++i) {
            const double s = from + step * i;
            if ((v.bridge || elevated) && s > v.pylons.front() - step * 0.5 && s < v.pylons.back() + step * 0.5) continue;
            for (double d = 0.0; d < step * 0.45; d += 1.0) {                                      
                if (clear(s + d)) {
                    v.piers.push_back(s + d);
                    break;
                }
                if (d > 0.0 && clear(s - d)) {
                    v.piers.push_back(s - d);
                    break;
                }
            }
        }
        // A winding street can occupy the entire search radius at the
        // nominal support. Rebalance the open span between its neighbours
        // without touching the intentionally clear spans over waterways.
        if (v.bridge || v.river || v.crossing) continue;
        for (std::size_t i=0;i<=v.piers.size();++i) {
            const double left=i ? v.piers[i-1] : from;
            const double right=i<v.piers.size() ? v.piers[i] : to;
            if (right-left<1.6*kPierSpacing) continue;
            const double centre=.5*(left+right);
            for (double d=0.;d<centre-left-12.;d+=.5) {
                double s=centre+d;
                if (!clear(s)) {
                    s=centre-d;
                    if (d==0. || !clear(s)) continue;
                }
                v.piers.insert(v.piers.begin()+std::ptrdiff_t(i),s);
                break;
            }
        }
    }
}

double Viaduct::ease(double s) const {
    if (s <= s0 || s >= s1) return 0.0;
                                                                                         
    const double f = std::clamp(std::min(s - s0, s1 - s) / ramp, 0.0, 1.0);
    constexpr double c = 0.2, k = 1.0 / (1.0 - c);                                            
    if (f < c) return k * f * f / (2.0 * c);
    if (f > 1.0 - c) return 1.0 - k * (1.0 - f) * (1.0 - f) / (2.0 * c);
    return k * (f - c * 0.5);
}

double Viaduct::top(double s, double ground) const {
    double e = ease(s);
    if (e <= 0.0) return ground;
    const double base = glm::mix(h0, h1, std::clamp((s - s0) / (s1 - s0), 0.0, 1.0));
    // A bend can bring the bank almost to the village stop line. Keep
    // the clear opening over the bank but let the deck finish climbing
    // above the shallow margins. The middle 60% of the span retains the
    // full surveyed clearance. Normal approaches keep their exact profile.
    if (river && rise>.136*ramp) {
        const double slope=std::abs(h1-h0)/(s1-s0);
        const double run=std::min(.2*(s1-s0),1.25*rise/std::max(.04,.152-slope));
        const double gap=std::min(s-s0,s1-s);
        if (run>ramp && gap<run) e=ease(s0+ramp*(gap/run));
    }
    return (river ? base : glm::mix(ground, base, e)) + rise * e;
}

void bridgeStrait(RoadNet& net, const terrain::Island& island, const std::vector<Town>& towns) {
    for (const Town& t : towns) {
        if (!t.bridged) continue;
        for (std::size_t ri = 0; ri < net.roads.size(); ++ri) {
            const std::vector<glm::dvec2>& p = net.roads[ri].pts;
            const std::size_t ia = std::size_t(std::find(p.begin(), p.end(), t.bridgeA) - p.begin());
            const std::size_t ib = std::size_t(std::find(p.begin(), p.end(), t.bridgeB) - p.begin());
            if (ia == 0 || ib + 1 >= p.size() || ib <= ia) continue;
            Road bridge = net.roads[ri], after = net.roads[ri];
            after.pts.assign(p.begin() + std::ptrdiff_t(ib), p.end());
            net.roads[ri].pts.resize(ia + 1);
            const glm::dvec2 a = t.bridgeA, b = t.bridgeB;
            const double len = glm::length(b - a);
            const int n = int(std::ceil(len / 8.0));
            bridge.pts.clear();
            for (int k = 0; k <= n; ++k) bridge.pts.push_back(k == n ? b : glm::mix(a, b, double(k) / n));

            Viaduct v;
            v.road = net.roads.size();
            v.bridge = true;
            v.s0 = 0.0, v.s1 = len;
            v.ramp = std::min(kBridgeRamp, len * 0.3);
            v.h0 = roadHeight(island, a), v.h1 = roadHeight(island, b);
            const auto at = [&](double s) { return a + (b - a) * (s / len); };
            const auto base = [&](double s) { return glm::mix(v.h0, v.h1, s / len); };
            double w0 = len, w1 = 0.0;              
            for (double s = 0.0; s <= len; s += 8.0) {
                const bool sea = island.shore(at(s)) < 0.0;
                if (sea) w0 = std::min(w0, s), w1 = std::max(w1, s);
                if (s < v.ramp || s > len - v.ramp) continue;
                const double need = sea ? kBridgeClear + kDeckDepth : roadHeight(island, at(s)) + kDeckDepth + 1.0;
                v.rise = std::max(v.rise, need - base(s));
            }
            const double mid = w0 < w1 ? (w0 + w1) * 0.5 : len * 0.5;
            v.pylons = {mid - kMainSpan * 0.5, mid + kMainSpan * 0.5};
            v.a0 = v.s1, v.a1 = v.s0;
            for (std::size_t k = 0; k <= std::size_t(n); ++k) {
                const double s = len * double(k) / n;
                if (v.top(s, roadHeight(island, at(s))) - island.ground(at(s)) < kOpenHeight) continue;
                v.a0 = std::min(v.a0, s), v.a1 = std::max(v.a1, s);
            }
            net.roads.push_back(std::move(bridge));
            net.roads.push_back(std::move(after));
            net.viaducts.push_back(std::move(v));
            break;
        }
    }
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
    if (best == 0) return;                          
    bc.s0 = std::floor(bc.s0 / 8.0) * 8.0, bc.s1 = std::ceil(bc.s1 / 8.0) * 8.0;                      
    Road& r = net.roads[best];
    r.kind = RoadKind::Highway;
    r.width = kHighwayWidth;
                                                                            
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
                                                                                         
    for (std::size_t k = 0; k < bc.under.size(); ++k)
        v.rise = std::max(v.rise, roadHeight(island, bc.underAt[k]) + kClearance + kDeckDepth - base(bc.under[k]));
    for (double s = v.s0 + kRampLength; s < v.s1 - kRampLength; s += 4.0)
        v.rise = std::max(v.rise, roadHeight(island, pointAt(r, at, s)) + kDeckDepth + 1.0 - base(s));
                                                                                           
    v.a0 = v.s1, v.a1 = v.s0;
    for (std::size_t k = 0; k < r.pts.size(); ++k) {
        if (!v.over(at[k])) continue;
        if (v.top(at[k], roadHeight(island, r.pts[k])) - island.ground(r.pts[k]) < kOpenHeight) continue;
        v.a0 = std::min(v.a0, at[k]), v.a1 = std::max(v.a1, at[k]);
    }
    net.viaducts.push_back(std::move(v));
}

}                   
