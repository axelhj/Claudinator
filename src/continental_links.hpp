#pragma once
#include "plan.hpp"
#include <algorithm>

namespace town {
inline void addContinentalRoads(RoadNet& net, const terrain::Island& land, const std::vector<Airfield>& fields, const Railway& rail) {
    std::vector<glm::dvec2> junctions, remote;
    for (const Road& road : net.roads)
        if (road.hood < 0 && road.kind == RoadKind::Arterial && !road.pts.empty() && glm::length(road.pts.front()) < 80000.0)
            junctions.push_back(road.pts.front());
    const auto append = [&](std::vector<glm::dvec2> path, bool highway = false) {
        RoadNet::Box bounds{path.front(), path.front()};
        for (const auto p : path) bounds.lo = glm::min(bounds.lo, p), bounds.hi = glm::max(bounds.hi, p);
        net.lo = glm::min(net.lo, bounds.lo), net.hi = glm::max(net.hi, bounds.hi);
        net.bounds.push_back(bounds);
        net.roads.push_back({highway ? RoadKind::Highway : RoadKind::Arterial,
                             highway ? kHighwayWidth : kCountryWidth, 0.0, -1, false, std::move(path)});
        net.roads.back().town = -1;
        net.roads.back().continental = true;
    };
    for (const Airfield& a : fields) {
        if (a.town >= 0) continue;
        const auto outside = a.accessEnd();
        remote.push_back(outside);
        append({outside, a.at(kGateU, a.apronTo() + 180.0), a.at(kGateU, a.apronTo() + 40.0), a.gate()});
    }
    std::stable_sort(remote.begin(), remote.end(), [](glm::dvec2 a, glm::dvec2 b) { return glm::length(a) < glm::length(b); });
    for (const glm::dvec2 a : remote) {
        auto near = junctions;
        std::stable_sort(near.begin(), near.end(), [&](glm::dvec2 b, glm::dvec2 c) { return glm::distance(a, b) < glm::distance(a, c); });
        bool joined = false;
        for (std::size_t j = 0; j < std::min(std::size_t(8), near.size()) && !joined; ++j) {
            const glm::dvec2 b = near[j], d = b - a;
            const double length = glm::length(d);
            if (length < 800.0 || length > 95000.0) continue;
            const glm::dvec2 side(-d.y / length, d.x / length);
            const int count = int(std::ceil(length / 340.0));
            for (double bend : {0.045, -0.07, 0.13, -0.13, 0.0}) {
                std::vector<glm::dvec2> path{a};
                double previous = land.ground(a);
                for (int i = 1; i <= count; ++i) {
                    const double t = double(i) / count;
                    const auto p = a + d * t + side * (length * bend * 4.0 * t * (1.0 - t));
                    const double h = land.ground(p);
                    if (land.shore(p) < 70.0 || std::abs(h - previous) > 0.09 * length / count) break;
                    const auto mid = (path.back() + p) * 0.5;
                    const double reach = glm::distance(path.back(), p) * 0.5 + 16.0;
                    if (rail.distance(mid, reach) < reach || std::any_of(fields.begin(), fields.end(),
                        [&](const Airfield& f) { return f.covers(mid, reach); })) break;
                    path.push_back(p);
                    previous = h;
                }
                if (path.size() != std::size_t(count + 1)) continue;
                bool crossing = false;
                for (std::size_t k = 1; k < path.size() && !crossing; ++k) {
                    const auto p = path[k - 1], q = path[k], lo = glm::min(p, q), hi = glm::max(p, q);
                    for (std::size_t j = 0; j < net.roads.size() && !crossing; ++j) {
                        const auto& box = net.bounds[j];
                        if (glm::any(glm::greaterThan(box.lo, hi)) || glm::any(glm::lessThan(box.hi, lo))) continue;
                        const auto& pts = net.roads[j].pts;
                        for (std::size_t n = 1; n < pts.size() && !crossing; ++n) {
                            const auto hit = segmentCross(p, q, pts[n - 1], pts[n]);
                            crossing = hit && hit->x > 1e-6 && hit->x < 1.0 - 1e-6 &&
                                       hit->y > 1e-6 && hit->y < 1.0 - 1e-6;
                        }
                    }
                }
                if (crossing) continue;
                append(std::move(path), true);
                joined = true;
                break;
            }
        }
        junctions.push_back(a);
    }
}
}
