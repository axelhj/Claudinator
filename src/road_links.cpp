                                                                                            
                                                                                         
#include "junction.hpp"
#include "roads.hpp"

#include "airfield_clearance.hpp"

#include "rng.hpp"
#include "route.hpp"
#include "motorway.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>
#include <unordered_map>

namespace town {
namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kLinkReach = 450.0;                                                  
constexpr double kLinkCone = 35.0;                                  
constexpr double kSnap = 3.0;                                                    

glm::dvec2 nearestOf(const std::vector<glm::dvec2>& pts, glm::dvec2 p) {
    return *std::min_element(pts.begin(), pts.end(), [&](glm::dvec2 a, glm::dvec2 b) { return glm::length(a - p) < glm::length(b - p); });
}

                                                                                              
                                                          
template <class Skip>
bool nodeOne(Road& a, Road& b, const Skip& skip) {
    // Long regional routes can share a large bounding box but only
    // meet at a single gate. Reject disjoint runs of segments without
    // changing the order of the surviving crossing and snap tests.
    constexpr std::size_t run=16;
    std::vector<RoadNet::Box> boxes;
    if (a.pts.size()>8 && b.pts.size()>2*run) {
        boxes.resize((b.pts.size()-2)/run+1);
        for (std::size_t k=1;k<b.pts.size();++k) {
            auto& box=boxes[(k-1)/run];
            if ((k-1)%run==0) box.lo=box.hi=b.pts[k-1];
            box.lo=glm::min(box.lo,b.pts[k]);
            box.hi=glm::max(box.hi,b.pts[k]);
        }
    }
    for (std::size_t ka = 1; ka < a.pts.size(); ++ka) {
        const glm::dvec2 a0 = a.pts[ka - 1], a1 = a.pts[ka];
        const auto lo=glm::min(a0,a1)-1.e-6,hi=glm::max(a0,a1)+1.e-6;
        for (std::size_t kb = 1; kb < b.pts.size(); ++kb) {
            if (!boxes.empty() && (kb-1)%run==0) {
                const auto& box=boxes[(kb-1)/run];
                if (lo.x>box.hi.x || lo.y>box.hi.y || hi.x<box.lo.x || hi.y<box.lo.y) {
                    kb+=run-1;
                    continue;
                }
            }
            const glm::dvec2 b0 = b.pts[kb - 1], b1 = b.pts[kb];
            const auto x = segmentCross(a0, a1, b0, b1);
            if (!x) continue;
            const glm::dvec2 p = a0 + (a1 - a0) * x->x;
            if (skip(p)) continue;
                                                                          
            const auto near = [&](glm::dvec2 q) { return glm::length(q - p) < 1e-6; };
            if ((near(a0) || near(a1)) && (near(b0) || near(b1))) continue;
                                                                
            glm::dvec2 at = p;
            for (const glm::dvec2 q : {b0, b1, a0, a1})
                if (glm::length(q - p) < (a.hood >= 0 && b.hood >= 0 ? .05 : kSnap)) {
                    at = q;
                    break;
                }
            bool changed = false;
            for (auto [r, k, q0, q1] : {std::tuple{&a, ka, a0, a1}, std::tuple{&b, kb, b0, b1}}) {
                if (at == q0 || at == q1) continue;


                if (k >= 2 && r->pts[k-2] == at && glm::distance(at,q0) < kSnap) {
                    r->pts.erase(r->pts.begin() + std::ptrdiff_t(k-1));
                    changed = true;
                    continue;
                }
                if (k+1 < r->pts.size() && r->pts[k+1] == at && glm::distance(at,q1) < kSnap) {
                    r->pts.erase(r->pts.begin() + std::ptrdiff_t(k));
                    changed = true;
                    continue;
                }
                r->pts.insert(r->pts.begin() + std::ptrdiff_t(k), at);
                changed = true;
            }
            if (changed) return true;
        }
    }
    return false;
}

}              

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
            if (glm::length(out) < ringRadius(island, hoods, deg) - 5.0) continue;                    
            const glm::dvec2 dir = glm::normalize(e - prev);
            if (glm::dot(dir, glm::normalize(out)) < 0.5) continue;                    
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
    std::vector<RoadNet::Box> boxes(roads.size());
    const auto refresh = [&](std::size_t i) { box(roads[i], boxes[i].lo, boxes[i].hi); };
    std::unordered_map<int, std::vector<std::size_t>> local;
    for (std::size_t i = 0; i < roads.size(); ++i) {
        refresh(i);
        if (roads[i].hood >= 0) local[startsWithRing ? roads[i].hood : 0].push_back(i);
    }
    const auto node = [&](std::size_t i, std::size_t j) {
            const auto& [alo, ahi] = boxes[i];
            const auto& [blo, bhi] = boxes[j];
            if (alo.x > bhi.x || blo.x > ahi.x || alo.y > bhi.y || blo.y > ahi.y) return;
            const auto skip = [&](glm::dvec2 p) {
                return std::any_of(net.viaducts.begin(), net.viaducts.end(), [&](const auto& deck) {
                    return (deck.road == i || deck.road == j) && deck.over(arcLength(roads[deck.road], p));
                });
            };
            if (nodeOne(roads[i], roads[j], skip)) {
                for (int guard = 1; guard < 16 && nodeOne(roads[i], roads[j], skip); ++guard) {}
                refresh(i);
                refresh(j);
            }
    };
    for (std::size_t i = first; i < roads.size(); ++i) {
        if (roads[i].hood >= 0) continue;
        for (std::size_t j = 0; j < roads.size(); ++j)
            if (j != i && !(roads[j].hood < 0 && j >= first && j < i)) node(i, j);
    }

    for (const auto& [hood, group] : local)
        for (const auto i : group)
            for (const auto j : group) if (j > i) node(i, j);
}

bool linkIsolatedTowns(RoadNet& net, const terrain::Island& land, const std::vector<Town>& towns,
                       const std::vector<Airfield>& airfields) {
    if (net.roads.empty()) return false;
    std::vector<std::size_t> parent(net.roads.size());
    std::iota(parent.begin(), parent.end(), 0);
    const auto root = [&](std::size_t road) {
        while (parent[road] != road) {
            parent[road] = parent[parent[road]];
            road = parent[road];
        }
        return road;
    };
    struct Access {
        std::size_t road;
        glm::dvec2 point{};
        double distance = std::numeric_limits<double>::infinity();
    };
    std::vector<Access> access(towns.size(), {net.roads.size()});
    JunctionMap<std::size_t> junctions;
    for (std::size_t i = 0; i < net.roads.size(); ++i) {
        const Road& r = net.roads[i];
        for (const glm::dvec2 p : r.pts) {
            const JunctionKey key(p);
            const auto [it, inserted] = junctions.emplace(key, i);
            if (!inserted) parent[root(i)] = root(it->second);
            if (r.town < 0 || std::size_t(r.town) >= towns.size() || r.kind == RoadKind::Highway) continue;
            const double distance = glm::distance(p, towns[r.town].centre);
            if (distance < access[r.town].distance) access[r.town] = {i, p, distance};
        }
    }
    const auto reserved = [&](glm::dvec2 p) {
        return std::any_of(airfields.begin(), airfields.end(), [&](const Airfield& a) { return a.covers(p, 32.0); });
    };
    bool added = false;
    for (const auto& a : access) {
        if (a.road >= parent.size() || root(a.road) == root(0)) continue;
        struct Join { double distance; std::size_t road, segment; glm::dvec2 point; };
        std::vector<Join> targets;
        for (const auto& b : access) {
            if (b.road >= parent.size() || root(b.road) != root(0)) continue;
            const double distance = glm::distance(a.point, b.point);
            if (distance <= kRegionalRoadReach) targets.push_back({distance, b.road, 0, b.point});
        }
        const auto nearer = [](const Join& a, const Join& b) { return a.distance < b.distance; };
        std::stable_sort(targets.begin(), targets.end(), nearer);
        targets.resize(std::min(std::size_t(4), targets.size()));



        std::vector<Join> corridors;
        for (std::size_t i = 0; i < parent.size(); ++i) {
            const Road& road = net.roads[i];
            if (road.kind == RoadKind::Street || root(i) != root(0) ||
                std::any_of(net.viaducts.begin(), net.viaducts.end(), [i](const Viaduct& v) { return v.road == i; }))
                continue;
            Join best{kRegionalRoadReach, i, 0, {}};
            for (std::size_t k = 1; k < road.pts.size(); ++k) {
                const auto from = road.pts[k - 1], to = road.pts[k], d = to - from;
                const double lengthSquared = glm::dot(d, d);
                if (lengthSquared <= 0.0) continue;
                auto point = from + d * std::clamp(glm::dot(a.point - from, d) / lengthSquared, 0.0, 1.0);
                if (glm::distance(point, from) < 1.0) point = from;
                else if (glm::distance(point, to) < 1.0) point = to;
                const double distance = glm::distance(point, a.point);
                if (distance < best.distance && !reserved(point)) best = {distance, i, k, point};
            }
            if (best.segment) corridors.push_back(best);
        }
        std::stable_sort(corridors.begin(), corridors.end(), nearer);
        targets.insert(targets.end(), corridors.begin(), corridors.begin() + std::min(std::size_t(6), corridors.size()));
        for (const auto& b : targets) {
            auto path = routeOverLand(land, a.point, b.point, [&](glm::dvec2 p) { return reserved(p) ? 1e6 : 0.0; });
            if (path.size() < 2) continue;
            if (std::any_of(airfields.begin(), airfields.end(), [&](const Airfield& field) {
                return crossesAirfield(field, path, 32.);
            })) continue;
            auto& points = net.roads[b.road].pts;
            if (b.segment && b.point != points[b.segment - 1] && b.point != points[b.segment])
                points.insert(points.begin() + std::ptrdiff_t(b.segment), b.point);
            net.roads.push_back({RoadKind::Arterial, kCountryWidth, 0.0, -1, false, std::move(path)});
            parent[root(a.road)] = root(b.road);
            added = true;
            break;
        }
    }
    return added;
}

void linkAirfields(RoadNet& net, const terrain::Island& land, const std::vector<Airfield>& airfields) {
    struct Join {
        double distance;
        std::size_t road, segment;
        glm::dvec2 at;
    };
    for (const Airfield& a : airfields) {
        const glm::dvec2 gate = a.gate(), behind = a.at(kGateU, a.apronTo() + 40.0);
        std::vector<Join> joins;
        const auto penalty = [&](glm::dvec2 p) {
            for (const Airfield& field : airfields) {
                if (!field.covers(p,32.)) continue;
                if (&field!=&a) return 120.;
                const auto q=field.local(p);
                if (q.y<a.apronFrom()+15. || field.onCrossPad(q,32.) ||
                    (field.widebodyAirport() && hub::paved(q,45.))) return 120.;
            }
            return 0.0;
        };
        for (std::size_t i = 0; i < net.roads.size(); ++i) {
            const Road& r = net.roads[i];
            if (r.hood < 0 && r.kind != RoadKind::Highway && r.kind != RoadKind::Arterial) continue;
            if (std::any_of(net.viaducts.begin(), net.viaducts.end(), [&](const Viaduct& v) { return v.road == i; })) continue;
            Join best{22000.0, i, 0, {}};
            for (std::size_t k = 1; k < r.pts.size(); ++k) {
                const glm::dvec2 p = r.pts[k - 1], d = r.pts[k] - p;
                const glm::dvec2 q = p + d * std::clamp(glm::dot(behind - p, d) / std::max(glm::dot(d, d), 1e-9), 0.0, 1.0);
                const double distance = glm::length(q - behind) + (r.kind == RoadKind::Highway ? 420.0 : 0.0)
                                      + (r.hood >= 0 ? 6200.0 : 0.0)
                                      + (a.local(q).y <= a.apronFrom() + 20.0 ? 4500.0 : 0.0);
                if (distance < best.distance && penalty(q) == 0.0)
                    best = {distance, i, k, q};
            }
            if (best.segment) joins.push_back(best);
        }
        std::stable_sort(joins.begin(), joins.end(), [](const Join& x, const Join& y) { return x.distance < y.distance; });
        const auto clear = [&](const std::vector<glm::dvec2>& path, double slope) {
            for (std::size_t i = 1; i < path.size(); ++i) {
                const auto p = path[i - 1], q = path[i];
                // Only the final straight spur from behind to the gate may enter the pad.
                for (const auto& field : airfields)
                    if (crossesAirfield(field, p, q, &field == &a ? 16. : 32.)) return false;
                const int parts = std::max(1, int(std::ceil(glm::distance(p, q) / 8.0)));
                const double length = glm::distance(p, q) / parts;
                double last = roadHeight(land, p);
                for (int k = 1; k <= parts; ++k) {
                    const auto at = glm::mix(p, q, double(k) / parts);
                    const double h = roadHeight(land, at);
                    if (land.shore(at) < 0.0 ||
                        (length > .01 && std::abs(h - last) > slope * length)) return false;
                    last = h;
                }
            }
            return true;
        };
        bool linked = false;

        for (const double slope : {0.12, 0.18, 0.29}) {
            for (const Join& j : joins) {
                auto& pts = net.roads[j.road].pts;
                const auto first = pts[j.segment - 1], last = pts[j.segment];
                const bool snapFirst = glm::distance(j.at, first) < kSnap, snapLast = glm::distance(j.at, last) < kSnap;
                const auto at = snapFirst ? first : snapLast ? last : j.at;
                std::vector<glm::dvec2> path{at, behind};
                if (!clear(path, slope)) {
                    path = routeOverLand(land, at, behind, penalty, .10);
                    skirtApronCorner(a, path);
                }
                if ((path.size() < 2 || !clear(path, slope)) && slope > 0.12) {
                    const auto axis = behind - at;
                    const double length = glm::length(axis);
                    const glm::dvec2 side(-axis.y, axis.x);
                    const int parts = std::max(2, int(std::ceil(length / 45.0)));
                    for (const double bend : {0.35, -0.35, 0.55, -0.55, 0.70, -0.70}) {
                        path = {at};
                        for (int k = 1; k < parts; ++k) {
                            const double t = double(k) / parts;
                            path.push_back(at + t * axis + (4.0 * t * (1.0 - t) * bend) * side);
                        }
                        path.push_back(behind);
                        if (clear(path, slope)) break;
                    }
                }
                if (path.size() < 2 || !clear(path, slope)) continue;
                for (std::size_t i = 0; i < net.roads.size(); ++i) {
                    const auto& road = net.roads[i];
                    if (road.kind != RoadKind::Highway || i == j.road) continue;
                    if (std::any_of(net.viaducts.begin(), net.viaducts.end(), [i](const auto& v) { return v.road == i; })) continue;
                    alignMotorwayJunction(road, path, [&](auto p, auto node, auto q) {
                        return clear({p, node, q}, slope);
                    });
                }
                if (!snapFirst && !snapLast) pts.insert(pts.begin() + std::ptrdiff_t(j.segment), at);
                path.push_back(gate);
                Road road{RoadKind::Arterial, kCountryWidth, 0.0, -1, false, std::move(path)};
                road.town = -1;
                net.roads.push_back(std::move(road));
                linked = true;
                break;
            }
            if (linked) break;
        }
    }
}

std::vector<Segment> segments(const RoadNet& net) {
    std::vector<Segment> out;
    for (const Road& r : net.roads)
        for (std::size_t i = 1; i < r.pts.size(); ++i)
            out.push_back({r.pts[i - 1], r.pts[i], r.width, r.kind});
    return out;
}

}                   
