#include "roads.hpp"

#include "airfields.hpp"

#include "grid.hpp"
#include "rng.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <unordered_map>

namespace town {
namespace {

constexpr double kPi = 3.14159265358979323846;

glm::dvec2 nearestPoint(const std::vector<glm::dvec2>& pts, glm::dvec2 p) {
    return *std::min_element(pts.begin(), pts.end(), [&](glm::dvec2 a, glm::dvec2 b) {
        return glm::length(a - p) < glm::length(b - p);
    });
}

// Arc round downtown, open towards the beach (kRingArc0..kRingArc1 from the beach direction, a
// point every kRingStep); the radius (ringRadius) wanders, so the road bends in and out. Both
// ends run straight on down to the shore.
constexpr double kRingStep = 7.5;  // degrees between ring points

Road ringRoad(const terrain::Island& island, const std::vector<Neighbourhood>& hoods) {
    Road ring{RoadKind::Ring, kRingWidth, 0.0, -1, false, {}};
    const glm::dvec2 b = island.beachDir();
    const double base = std::atan2(b.y, b.x);
    for (double deg = kRingArc0; deg <= kRingArc1 + 1e-9; deg += kRingStep) {
        const double a = base + deg * kPi / 180.0;
        ring.pts.push_back(grid::kTownCentre +
                           ringRadius(island, hoods, deg) * glm::dvec2(std::cos(a), std::sin(a)));
    }
    const auto toShore = [&](glm::dvec2 p) {
        double d = 0.0;
        while (d < 1500.0 && island.shore(p + b * (d + 10.0)) > 90.0) d += 10.0;
        return p + b * d;
    };
    ring.pts.insert(ring.pts.begin(), toShore(ring.pts.front()));
    ring.pts.push_back(toShore(ring.pts.back()));
    return ring;
}

constexpr double kRingJoin = 140.0;  // m a street end may run on to meet the ring

// Runs the street end `end` (coming from `prev`) straight on to the ring if it meets it within
// kRingJoin at a fair angle without crossing another street; the meeting point becomes a ring
// vertex. Returns it, or nothing.
std::optional<glm::dvec2> joinRing(RoadNet& net, std::size_t self, glm::dvec2 prev, glm::dvec2 end) {
    const glm::dvec2 dir = glm::normalize(end - prev), far = end + dir * kRingJoin;
    std::vector<glm::dvec2>& ring = net.roads[0].pts;
    std::optional<glm::dvec2> best;
    std::size_t seg = 0;
    for (std::size_t k = 1; k < ring.size(); ++k) {
        const auto x = segmentCross(end, far, ring[k - 1], ring[k]);
        if (!x || (best && x->x >= best->x)) continue;
        const glm::dvec2 along = glm::normalize(ring[k] - ring[k - 1]);
        if (std::abs(glm::dot(along, dir)) > 0.6) continue;  // too shallow: no junction
        best = x, seg = k - 1;
    }
    if (!best) return std::nullopt;
    glm::dvec2 at = end + (far - end) * best->x;
    for (std::size_t i = 1; i < net.roads.size(); ++i)
        for (std::size_t k = 1; i != self && k < net.roads[i].pts.size(); ++k) {
            const auto x = segmentCross(end, at, net.roads[i].pts[k - 1], net.roads[i].pts[k]);
            if (x && x->x > 1e-3) return std::nullopt;
        }
    if (glm::length(at - ring[seg]) < 3.0) return ring[seg];
    if (glm::length(at - ring[seg + 1]) < 3.0) return ring[seg + 1];
    ring.insert(ring.begin() + std::ptrdiff_t(seg + 1), at);
    return at;
}

// Runs road i's last point on to the nearest other road whose corridor edge is within `reach`:
// an end on it already becomes a vertex of it; else a link to it, unless that would turn back
// or cross a road. Never on to the highway (no access but at its ends): near it is blocked
// (an end already on it is one of its ends), unless it is up on its viaduct there. 1 = joined, 0 = nothing within reach, -1 = blocked.
int joinNearest(std::vector<Road>& roads, const std::vector<Viaduct>& viaducts, std::size_t i, double reach) {
    const Road& r = roads[i];
    const glm::dvec2 e = r.pts.back();
    double best = std::numeric_limits<double>::max(), centre = 0.0;
    std::size_t bj = 0, bk = 0;
    const auto raised = [&](std::size_t j, glm::dvec2 p) {
        for (const Viaduct& v : viaducts)
            if (v.road == j && v.clearUnder(arcLength(roads[j], p))) return true;
        return false;
    };
    for (std::size_t j = 0; j < roads.size(); ++j) {
        if (j == i || raised(j, e)) continue;
        for (std::size_t k = 1; k < roads[j].pts.size(); ++k) {
            const double d = segmentDistance(e, roads[j].pts[k - 1], roads[j].pts[k]);
            if (d - roads[j].halfCorridor() < best) best = d - roads[j].halfCorridor(), centre = d, bj = j, bk = k;
        }
    }
    if (best >= reach) return 0;
    if (roads[bj].kind == RoadKind::Highway && centre >= 1.5) return -1;  // ends on it: one of its ends
    Road& o = roads[bj];
    const glm::dvec2 x = closestOnSegment(e, o.pts[bk - 1], o.pts[bk]);
    // Not turning back on itself, and not a stub of a link.
    const glm::dvec2 last = glm::normalize(e - r.pts[r.pts.size() - 2]);
    const bool on = centre < 1.5;
    bool crosses = !on && glm::dot(glm::normalize(x - e), last) < 0.2;
    for (std::size_t j = 0; j < roads.size() && !crosses && !on; ++j)
        for (std::size_t k = 1; j != i && j != bj && k < roads[j].pts.size() && !crosses; ++k)
            crosses = segmentCross(e, x, roads[j].pts[k - 1], roads[j].pts[k]).has_value() && !raised(j, e);
    if (crosses) return -1;
    glm::dvec2 at = x;  // a vertex of the other road, as streets join
    if (glm::length(o.pts[bk - 1] - x) < 2.0) at = o.pts[bk - 1];
    else if (glm::length(o.pts[bk] - x) < 2.0) at = o.pts[bk];
    else o.pts.insert(o.pts.begin() + std::ptrdiff_t(bk), x);
    if (!on) roads[i].pts.push_back(at);
    else roads[i].pts.back() = at;
    return 1;
}

// Ends that are neither junctions nor cul-de-sacs (a collector's two ends) and stop short of
// another road run on to it, so that road's sidewalk does not pass across their mouth.
void joinLooseEnds(RoadNet& net) {
    constexpr double kLooseReach = 20.0;
    std::vector<Road>& roads = net.roads;
    for (std::size_t i = 0; i < roads.size(); ++i)
        for (const bool back : {false, true}) {
            Road& r = roads[i];
            if (r.sidewalk <= 0.0 || r.pts.size() < 2 || (back && r.deadEnd)) continue;
            const glm::dvec2 e = back ? r.pts.back() : r.pts.front();
            bool junction = false;
            for (std::size_t j = 0; j < roads.size() && !junction; ++j)
                for (std::size_t k = 1; j != i && k < roads[j].pts.size() && !junction; ++k)
                    junction = segmentDistance(e, roads[j].pts[k - 1], roads[j].pts[k]) < 0.01;
            if (junction) continue;
            if (!back) std::reverse(r.pts.begin(), r.pts.end());
            joinNearest(roads, net.viaducts, i, kLooseReach);
            if (!back) std::reverse(roads[i].pts.begin(), roads[i].pts.end());
        }
}

// Dead ends whose turning circle (gen::bulbRadius plus its sidewalk) would reach another road
// (other neighbourhoods' streets pass close, arterials may start at a dead end's last point)
// join it (joinNearest), or end a point sooner till the circle is clear.
void settleDeadEnds(RoadNet& net) {
    std::vector<Road>& roads = net.roads;
    // Twice: an end joining beside one settled before may block it (streets on hills run on
    // beside other roads a long way, so no limit on the points dropped).
    for (int pass = 0; pass < 2; ++pass)
        for (std::size_t i = 0; i < roads.size(); ++i)
            while (roads[i].deadEnd && roads[i].pts.size() >= 3) {
                const Road& r = roads[i];
                const int joined = joinNearest(roads, net.viaducts, i, r.width * 0.5 + 3.5 + r.sidewalk + 1.0);
                if (joined == 0) break;  // clear
                if (joined == 1) roads[i].deadEnd = false;
                else roads[i].pts.pop_back();
            }
    // A short stub still blocked (one that ran on to the highway's road before it was the
    // highway) goes; the viaducts' road index follows.
    std::vector<Road> kept;
    for (std::size_t i = 0; i < roads.size(); ++i) {
        Road& r = roads[i];
        bool stub = false;
        if (r.deadEnd && r.pts.size() == 2 && glm::length(r.pts[1] - r.pts[0]) < 30.0) {
            const int joined = joinNearest(roads, net.viaducts, i, r.width * 0.5 + 3.5 + r.sidewalk + 1.0);
            if (joined == 1) roads[i].deadEnd = false;
            stub = joined == -1;
        }
        if (stub)
            for (Viaduct& v : net.viaducts) v.road -= v.road > kept.size() ? 1 : 0;
        else kept.push_back(r);
    }
    roads = std::move(kept);
}

constexpr double kShareLink = 40.0;  // a link this near one already built shares it
constexpr double kBranchCos = 0.766;  // and leaves it at 40 degrees or more

void linkTowns(RoadNet& net, const terrain::Island& island, const std::vector<Neighbourhood>& hoods,
               const std::vector<std::vector<glm::dvec2>>& verts, const std::vector<Town>& towns,
               const std::vector<Airfield>& airfields) {
    const auto clearsAirfields = [&](glm::dvec2 a, glm::dvec2 b) {
        const int steps = std::max(1, int(std::ceil(glm::distance(a, b) / 35.0)));
        for (const Airfield& field : airfields) {
            if (segmentDistance(field.centre, a, b) > field.length * .5 + 300) continue;
            for (int j = 0; j <= steps; ++j)
                if (field.covers(glm::mix(a, b, double(j) / steps), 32.0)) return false;
        }
        return true;
    };
    std::vector<std::vector<glm::dvec2>> at(towns.size());  // each town's street points
    for (std::size_t h = 0; h < hoods.size() && h < verts.size(); ++h)
        if (std::size_t(hoods[h].town) < at.size())
            at[std::size_t(hoods[h].town)].insert(at[std::size_t(hoods[h].town)].end(), verts[h].begin(), verts[h].end());
    if (!at.empty()) at[0].insert(at[0].end(), net.roads[0].pts.begin(), net.roads[0].pts.end());
    const auto inTown = [&](glm::dvec2 p, int t) {
        const Region g = hoodAt(island, hoods, p);
        return g.hood >= 0 && hoods[std::size_t(g.hood)].town == t;
    };
    const std::size_t first = net.roads.size();  // the links from here on, and their bounds
    std::vector<std::pair<glm::dvec2, glm::dvec2>> boxes;
    for (std::size_t t = 1; t < towns.size(); ++t) {
        const Town& to = towns[t];
        const int from = std::max(to.linkedTo, 0);
        if (to.route.size() < 2 || at[std::size_t(from)].empty() || at[t].empty()) continue;
        std::size_t s = 0, e = to.route.size() - 1;
        while (s < e && inTown(to.route[s], from)) ++s;
        while (e > s && inTown(to.route[e], int(t))) --e;
        const std::size_t leaveTown = s;
        // Where it runs along a link already built (both leave the same town), it branches off
        // that one after the last point they share: the nearest point of it, a vertex there.
        std::size_t onto = 0, seg = 0;
        for (std::size_t k = s; k + 1 < e; ++k)
            for (std::size_t o = first; o < net.roads.size(); ++o) {
                const auto [lo, hi] = boxes[o - first];
                if (glm::any(glm::lessThan(to.route[k], lo)) || glm::any(glm::greaterThan(to.route[k], hi))) continue;
                for (std::size_t j = 1; j < net.roads[o].pts.size(); ++j)
                    if (segmentDistance(to.route[k], net.roads[o].pts[j - 1], net.roads[o].pts[j]) < kShareLink)
                        s = k + 1, onto = o, seg = j;
            }
        // Every town by highway, a village by a country road.
        Road r = to.village ? Road{RoadKind::Arterial, kCountryWidth, 0.0, -1, false, {}}
                            : Road{RoadKind::Highway, kHighwayWidth, 0.0, -1, false, {}};
        r.town = -1;
        const auto add = [&](glm::dvec2 p) {
            if (r.pts.empty() || glm::length(p - r.pts.back()) > 5.0) r.pts.push_back(p);
        };
        if (onto > 0) {
            std::vector<glm::dvec2>& o = net.roads[onto].pts;
            const glm::dvec2 a = o[seg - 1], d = o[seg] - a;
            const glm::dvec2 q = a + d * std::clamp(glm::dot(to.route[s] - a, d) / glm::dot(d, d), 0.0, 1.0);
            if (clearsAirfields(q, to.route[s])) {
                if (glm::length(q - a) > 1.0 && glm::length(q - o[seg]) > 1.0) o.insert(o.begin() + std::ptrdiff_t(seg), q);
                add(q);
                // Off it at a fair angle while the chord still clears the airfields.
                while (s + 1 < e && std::abs(glm::dot(glm::normalize(to.route[s] - q), glm::normalize(d))) > kBranchCos &&
                       clearsAirfields(q, to.route[s + 1])) ++s;
            }
        }
        if (r.pts.empty()) {
            s = leaveTown;
            add(nearestPoint(at[std::size_t(from)], to.route[s]));
        }
        for (std::size_t k = s; k <= e; ++k) add(to.route[k]);
        const glm::dvec2 end = nearestPoint(at[t], to.route[e]);
        if (glm::length(end - r.pts.back()) <= 5.0) r.pts.back() = end;
        else r.pts.push_back(end);
        if (r.pts.size() < 2) continue;
        glm::dvec2 lo = r.pts.front(), hi = lo;
        for (const glm::dvec2 p : r.pts) lo = glm::min(lo, p), hi = glm::max(hi, p);
        boxes.push_back({lo - kShareLink, hi + kShareLink});
        net.roads.push_back(std::move(r));
    }
}

}  // namespace

RoadNet buildRoads(const terrain::Island& island, const std::vector<Neighbourhood>& hoods,
                   const std::vector<Town>& towns, const std::vector<Airfield>& airfields, std::vector<Harbour>* harbours) {
    RoadNet net;
    net.roads.push_back(ringRoad(island, hoods));
    // Each neighbourhood's street vertices (arterials end on them, so junctions are shared).
    std::vector<std::vector<glm::dvec2>> verts(hoods.size());
    for (int h = 0; h < int(hoods.size()); ++h) {
        std::optional<SquareSite> square;
        for (Road& r : buildStreets(island, hoods, h, square)) {
            verts[std::size_t(h)].insert(verts[std::size_t(h)].end(), r.pts.begin(), r.pts.end());
            r.town = hoods[std::size_t(h)].town;
            net.roads.push_back(std::move(r));
        }
        if (square) net.squares.push_back(*square);
    }
    if (verts[0].empty()) return net;  // no downtown streets: nothing to join

    // Street ends near the ring run on to it.
    std::vector<double> joins;  // ringDegrees of each junction
    std::vector<bool> ringed(hoods.size(), false);  // a street of the neighbourhood meets the ring
    for (std::size_t i = 1; i < net.roads.size(); ++i) {
        Road& r = net.roads[i];
        const std::size_t n = r.pts.size();
        if (const auto at = joinRing(net, i, r.pts[1], r.pts[0])) {
            r.pts.insert(r.pts.begin(), *at);
            joins.push_back(ringDegrees(island, *at));
            ringed[std::size_t(r.hood)] = true;
        }
        if (const auto at = joinRing(net, i, r.pts[n - 2], r.pts[n - 1])) {
            r.pts.push_back(*at);
            r.deadEnd = false;
            joins.push_back(ringDegrees(island, *at));
            ringed[std::size_t(r.hood)] = true;
        }
    }
    const std::vector<glm::dvec2> ring = net.roads[0].pts;  // a copy: roads grows below

    // Spokes from the ring's inland side and its two flanks into downtown, where no street
    // joins the ring within 30°.
    for (const double deg : {90.0, 180.0, 270.0}) {
        if (std::any_of(joins.begin(), joins.end(), [&](double j) { return std::abs(j - deg) < 30.0; }))
            continue;
        const glm::dvec2 p = *std::min_element(ring.begin(), ring.end(), [&](glm::dvec2 a, glm::dvec2 b) {
            return std::abs(ringDegrees(island, a) - deg) < std::abs(ringDegrees(island, b) - deg);
        });
        net.roads.push_back({RoadKind::Arterial, kArterialWidth, 0.0, -1, false,
                             {p, nearestPoint(verts[0], p)}});
    }

    // Suburbs whose streets don't reach the ring: an arterial from the ring's nearest point.
    for (std::size_t h = 1; h < hoods.size(); ++h) {
        if (!hoods[h].suburb || verts[h].empty() || ringed[h]) continue;
        const glm::dvec2 a = nearestPoint(ring, hoods[h].centre), b = nearestPoint(verts[h], a);
        net.roads.push_back({RoadKind::Arterial, kArterialWidth, 0.0, -1, false, {a, b}});
    }

    // Arterials along a minimum spanning tree (Prim) of each town's neighbourhoods that have
    // streets (not the suburbs: they hang off the ring), from the first of each.
    const auto endpoint = [&](int h, glm::dvec2 toward) {
        return nearestPoint(h == 0 ? ring : verts[std::size_t(h)], toward);
    };
    std::vector<int> joined{0};
    std::vector<int> waiting;
    std::vector<bool> seeded(towns.size() + 1, false);
    seeded[0] = true;
    for (int h = 1; h < int(hoods.size()); ++h) {
        if (verts[std::size_t(h)].empty() || hoods[std::size_t(h)].suburb) continue;
        const std::size_t t = std::size_t(hoods[std::size_t(h)].town);
        if (t < seeded.size() && !seeded[t]) seeded[t] = true, joined.push_back(h);
        else waiting.push_back(h);
    }
    while (!waiting.empty()) {
        double best = std::numeric_limits<double>::max();
        std::size_t bw = 0;
        int bj = 0;
        for (std::size_t w = 0; w < waiting.size(); ++w)
            for (const int j : joined) {
                if (hoods[std::size_t(j)].town != hoods[std::size_t(waiting[w])].town) continue;
                const double d = glm::length(hoods[std::size_t(waiting[w])].centre -
                                             hoods[std::size_t(j)].centre);
                if (d < best) best = d, bw = w, bj = j;
            }
        if (best == std::numeric_limits<double>::max()) break;
        const int h = waiting[bw];
        const glm::dvec2 a = endpoint(bj, hoods[std::size_t(h)].centre);
        const glm::dvec2 b = endpoint(h, hoods[std::size_t(bj)].centre);
        Rng r(rng::hash(island.seed(), 0xA27E, h, bj));
        const glm::dvec2 side = glm::dvec2(a.y - b.y, b.x - a.x) * double(r.uniform(-0.12f, 0.12f));
        net.roads.push_back({RoadKind::Arterial, kArterialWidth, 0.0, -1, false, {a, (a + b) * 0.5 + side, b}});
        net.roads.back().town = hoods[std::size_t(h)].town;
        if (bj == 0) ringed[std::size_t(h)] = true;
        joined.push_back(h);
        waiting.erase(waiting.begin() + std::ptrdiff_t(bw));
    }
    linkDowntown(net, island, hoods, verts);
    ringArterials(net, island, hoods, verts, ringed);
    pickHighway(net, island);
    linkTowns(net, island, hoods, verts, towns, airfields);
    bridgeStrait(net, island, towns);
    linkAirfields(net, island, airfields);
    if (harbours) linkHarbours(net, island, *harbours);
    nodeCrossings(net);
    joinLooseEnds(net);
    settleDeadEnds(net);
    finishHighway(net);
    gradeRoads(net, island);
    net.lo = glm::dvec2(1e18), net.hi = glm::dvec2(-1e18);
    net.towns.assign(std::max<std::size_t>(towns.size(), 1), {});
    net.bounds.assign(net.roads.size(), {});
    for (std::size_t i = 0; i < net.roads.size(); ++i)
        for (const glm::dvec2 p : net.roads[i].pts) {
            const Road& r = net.roads[i];
            net.bounds[i].lo = glm::min(net.bounds[i].lo, p), net.bounds[i].hi = glm::max(net.bounds[i].hi, p);
            net.lo = glm::min(net.lo, p), net.hi = glm::max(net.hi, p);
            if (r.town < 0 || std::size_t(r.town) >= net.towns.size()) continue;
            RoadNet::Box& b = net.towns[std::size_t(r.town)];
            b.lo = glm::min(b.lo, p), b.hi = glm::max(b.hi, p);
        }
    // Layers: greedy, each road the lowest one its kind's neighbours at its vertices lack.
    std::unordered_map<std::uint64_t, std::vector<std::size_t>> at;
    const auto key = [](glm::dvec2 p) { return grid::pack(std::int32_t(std::llround(p.x * 10.0)), std::int32_t(std::llround(p.y * 10.0))); };
    for (std::size_t i = 0; i < net.roads.size(); ++i)
        for (const glm::dvec2 p : net.roads[i].pts) at[key(p)].push_back(i);
    for (std::size_t i = 0; i < net.roads.size(); ++i) {
        unsigned used = 0;
        for (const glm::dvec2 p : net.roads[i].pts)
            for (const std::size_t o : at[key(p)])
                if (o < i && net.roads[o].kind == net.roads[i].kind) used |= 1u << net.roads[o].layer;
        int l = 0;
        while (l < kMaxLayer && (used >> l & 1u)) ++l;
        net.roads[i].layer = l;
    }
    return net;
}

std::vector<Segment> segments(const RoadNet& net) {
    std::vector<Segment> out;
    for (const Road& r : net.roads)
        for (std::size_t i = 1; i < r.pts.size(); ++i)
            out.push_back({r.pts[i - 1], r.pts[i], r.width, r.kind});
    return out;
}

double distanceToMainRoad(const RoadNet& net, glm::dvec2 p) {
    double d = std::numeric_limits<double>::max();
    for (std::size_t k = 0; k < net.roads.size(); ++k) {
        const Road& r = net.roads[k];
        if (r.hood >= 0 || (d < 1e17 && !net.near(k, p, d))) continue;
        for (std::size_t i = 1; i < r.pts.size(); ++i) d = std::min(d, segmentDistance(p, r.pts[i - 1], r.pts[i]));
    }
    return d;
}

}  // namespace town
