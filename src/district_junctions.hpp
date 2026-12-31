#pragma once

#include "roads.hpp"
#include <algorithm>
#include <vector>

namespace town {

inline bool atGrade(const RoadNet& net, std::size_t id, glm::dvec2 p) {
    double arc=-1.;
    for (const auto& deck:net.viaducts) if (deck.road==id) {
        if (arc<0.) arc=arcLength(net.roads[id],p);
        if (deck.over(arc)) return false;
    }
    return true;
}

inline void insertNode(Road& road, std::size_t k, glm::dvec2 p) {
    if (glm::distance(p, road.pts[k - 1]) > .001 && glm::distance(p, road.pts[k]) > .001)
        road.pts.insert(road.pts.begin() + std::ptrdiff_t(k), p);
}

inline void trimRedundantLinks(RoadNet& district, const RoadNet& regional, glm::dvec2 centre, double radius) {
    for (auto& link : district.roads) {
        if (link.hood >= 0 || link.kind != RoadKind::Collector || link.sidewalk <= 0.) continue;
        for (const bool reverse : {false, true}) {
            if (link.pts.size() < 3) break;
            const auto a = reverse ? link.pts.back() : link.pts.front();
            const auto b = reverse ? link.pts[link.pts.size() - 2] : link.pts[1];
            if (glm::distance(a, b) > 125.) continue;
            const auto connects = [&](glm::dvec2 p, const Road& route, std::size_t id) {
                for (const auto& road : district.roads) {
                    if (road.hood < 0 || std::find(road.pts.begin(), road.pts.end(), p) == road.pts.end()) continue;
                    for (std::size_t k = 1; k < road.pts.size(); ++k) {
                        const auto u = road.pts[k - 1], v = road.pts[k];
                        if (u != p && v != p) continue;
                        for (std::size_t j = 1; j < route.pts.size(); ++j) {
                            const auto hit = segmentCross(u, v, route.pts[j - 1], route.pts[j]);
                            if (!hit) continue;
                            const auto q = glm::mix(u, v, hit->x);
                            if (glm::distance(p, q) < 33. && atGrade(regional, id, q)) return true;
                        }
                    }
                }
                return false;
            };
            for (std::size_t id = 0; id < regional.roads.size(); ++id) {
                if (!regional.near(id, centre, radius)) continue;
                const auto& route = regional.roads[id];
                if (route.kind != RoadKind::Arterial || route.dirt) continue;
                bool crosses = false;
                for (std::size_t j = 1; j < route.pts.size(); ++j)
                    if (segmentCross(a, b, route.pts[j - 1], route.pts[j])) { crosses = true; break; }
                if (!crosses || !connects(a, route, id) || !connects(b, route, id)) continue;
                if (reverse) link.pts.pop_back();
                else link.pts.erase(link.pts.begin());
                break;
            }
        }
    }
}

inline void joinDistrict(RoadNet& district, const RoadNet& regional, glm::dvec2 centre, double radius) {
    trimRedundantLinks(district, regional, centre, radius);
    for (std::size_t id = 0; id < regional.roads.size(); ++id) {
        if (!regional.near(id, centre, radius)) continue;
        const auto& route = regional.roads[id];
        // Noding a collector can shift an arterial vertex by up to the
        // district's 3 m snap tolerance. Keep a shared terminal on the
        // original through street even if that moved it just out of reach.
        if (route.crosstown) for (auto end:{route.pts.front(),route.pts.back()}) {
            if (glm::any(glm::greaterThan(glm::abs(end-centre),glm::dvec2(radius)))) continue;
            for (auto& street:district.roads) {
                if (street.hood>=0 || street.kind==RoadKind::Collector || street.kind==RoadKind::Street) continue;
                std::size_t nearest=0;
                double best=3.001;
                for (std::size_t k=1;k<street.pts.size();++k) {
                    const double d=segmentDistance(end,street.pts[k-1],street.pts[k]);
                    if (d<best) best=d,nearest=k;
                }
                if (nearest) insertNode(street,nearest,end);
            }
        }
        for (std::size_t k = 1; k < route.pts.size(); ++k) {
            const auto a = route.pts[k - 1], b = route.pts[k];
            const auto lo = glm::min(a, b), hi = glm::max(a, b);
            if (glm::any(glm::greaterThan(lo, centre + radius)) ||
                glm::any(glm::lessThan(hi, centre - radius))) continue;
            for (Road& street : district.roads) {
                for (std::size_t j = street.pts.size(); j > 1; --j) {
                    const auto u = street.pts[j - 2], v = street.pts[j - 1];
                    if (std::max(u.x, v.x) < lo.x || std::min(u.x, v.x) > hi.x ||
                        std::max(u.y, v.y) < lo.y || std::min(u.y, v.y) > hi.y) continue;
                    const auto hit = segmentCross(a, b, u, v);
                    if (!hit) continue;
                    const auto p = glm::mix(a, b, hit->x);
                    if (atGrade(regional, id, p)) insertNode(street, j - 1, p);
                }
            }
        }
    }
}

template<class Visit>
void districtNodes(const RoadNet& net, std::size_t id, const Road& street, Visit visit) {
    const auto& road = net.roads[id];
    for (const auto p : street.pts) {
        if (!net.near(id, p, .001)) continue;
        for (std::size_t k = 1; k < road.pts.size(); ++k) {
            const auto a = road.pts[k - 1], b = road.pts[k];
            if (p.x < std::min(a.x, b.x) - .001 || p.x > std::max(a.x, b.x) + .001 ||
                p.y < std::min(a.y, b.y) - .001 || p.y > std::max(a.y, b.y) + .001) continue;
            if (segmentDistance(p, a, b) > .001 || !atGrade(net, id, p)) continue;
            if (glm::distance(a, p) > .001 && glm::distance(b, p) > .001) visit(k, p);
            break;
        }
    }
}

}
