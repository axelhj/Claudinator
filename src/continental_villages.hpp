#pragma once

#include "plan.hpp"
#include "road_components.hpp"
#include "village_approaches.hpp"
#include "site_clearance.hpp"
#include "route.hpp"

#include <algorithm>
#include <array>
#include <numbers>
#include <cmath>
#include <map>

namespace town {

inline bool continentalRoadClear(const Plan& plan,glm::dvec2 p,double margin,const SiteClearance* mask=nullptr) {
    return plan.bounds().contains(grid::cellAt(p.x, p.y)) && plan.island().shore(p) > std::max(28.0, margin * 0.5) &&
           !(mask ? mask->blocked(p,margin,margin) : plan.onAirfield(p,margin) || plan.onHarbour(p,margin)) &&
           !plan.waterReserved(p, margin) && !plan.nearRail(p, margin);
}

inline bool continentalPathClear(const Plan& plan,const std::vector<glm::dvec2>& path,const SiteClearance* mask=nullptr) {
    for (std::size_t i = 1; i < path.size(); ++i) {
        const int steps = std::max(1, int(std::ceil(glm::distance(path[i - 1], path[i]) / 45.0)));
        // The previous segment has already checked the shared endpoint.
        for (int j=i==1 ? 0 : 1;j<=steps;++j)
            if (!continentalRoadClear(plan, glm::mix(path[i - 1], path[i], double(j) / steps), 25.0,mask)) return false;
    }
    return path.size() >= 2;
}

inline std::size_t mainlandBackbone(const RoadNet& net, RoadComponents& components) {

    std::vector<double> length(net.roads.size());
    for (std::size_t i = 0; i < net.roads.size(); ++i) {
        const auto& road = net.roads[i];
        if (!road.continental) continue;
        const auto root = components.root(i);
        for (std::size_t k = 1; k < road.pts.size(); ++k)
            length[root] += glm::distance(road.pts[k - 1], road.pts[k]);
    }
    return std::size_t(std::max_element(length.begin(), length.end()) - length.begin());
}

inline void joinContinentalRoads(const Plan& plan, RoadNet& net) {
    const SiteClearance mask(plan.airfields(),plan.harbours(),60.);
    RoadComponents components(net);
    const auto main = mainlandBackbone(net, components);
    std::map<std::size_t, std::vector<glm::dvec2>> branches;
    for (std::size_t i = 0; i < net.roads.size(); ++i) {
        const auto& road = net.roads[i];
        const auto root = components.root(i);
        if (road.kind == RoadKind::Street || (root != main && road.hood >= 0)) continue;
        auto& points = branches[root];
        for (const auto p : road.pts) {
            if (!points.empty() && glm::distance(p, points.back()) < 950.0) continue;
            if (continentalRoadClear(plan,p,60.,&mask)) points.push_back(p);
        }
    }

    auto& connected = branches[main];
    const auto penalty = [&](glm::dvec2 p) { return continentalRoadClear(plan,p,30.,&mask) ? 0.0 : 1000.0; };
    for (int pass = 0; pass < 3; ++pass) {
        bool joined = false;
        for (auto& [root, branch] : branches) {
            if (root == main || branch.empty()) continue;
            struct Join { double length; glm::dvec2 from, to; };
            std::vector<Join> joins;
            for (const auto a : branch)
                for (const auto b : connected) {
                    const double length = glm::distance(a, b);
                    if (length >= 5.0 && length <= 96000.0) joins.push_back({length, a, b});
                }
            std::stable_sort(joins.begin(), joins.end(), [](const Join& a, const Join& b) { return a.length < b.length; });
            std::vector<Join> tried;
            for (const auto& candidate : joins) {
                if (tried.size() >= 5) break;
                if (std::any_of(tried.begin(), tried.end(), [&](const Join& j) {
                        return glm::distance(j.from, candidate.from) + glm::distance(j.to, candidate.to) < 2800.0;
                    })) continue;
                tried.push_back(candidate);

                std::vector<glm::dvec2> path;
                const auto d = candidate.to - candidate.from;
                const glm::dvec2 normal = glm::normalize(glm::dvec2(-d.y, d.x));
                const int parts = std::max(1, int(std::ceil(candidate.length / 300.0)));
                const double elevation=plan.island().ground(candidate.from);
                for (const double bend : {0.0, 0.07, -0.07, 0.16, -0.16, 0.24, -0.24}) {
                    path = {candidate.from};
                    double prev=elevation;
                    for (int j = 1; j <= parts; ++j) {
                        const double t = double(j) / parts;
                        const auto p = candidate.from + d * t + normal * (bend * candidate.length * 4.0 * t * (1.0 - t));
                        if (!continentalRoadClear(plan,p,60.,&mask)) break;
                        const double height = plan.island().ground(p);
                        if (std::abs(height - prev) > 0.10 * glm::distance(path.back(), p)) break;
                        path.push_back(p);
                        prev = height;
                    }
                    if (path.size() == std::size_t(parts + 1) && continentalPathClear(plan,path,&mask)) {
                        path.back() = candidate.to;
                        break;
                    }
                    path.clear();
                }
                if (path.empty() && (candidate.length < 43000.0 || tried.size() <= 2))
                    path = routeOverLand(plan.island(), candidate.from, candidate.to, penalty,
                                         kRouteMaxSlope, {}, 8500.0);
                if (!continentalPathClear(plan,path,&mask)) continue;
                net.roads.push_back({RoadKind::Arterial, kCountryWidth, 0.0, -1, false, std::move(path), 0, -1});
                net.roads.back().continental = true;
                connected.insert(connected.end(), branch.begin(), branch.end());
                branch.clear();
                joined = true;
                break;
            }
        }
        if (!joined) break;
    }
}

inline std::vector<glm::dvec2> distributeSettlementAnchors(const terrain::Island& land,
                                                           const std::vector<glm::dvec2>& anchors) {
    constexpr int sectorCount = 8;
    const auto centre = land.massif().placed ? land.massif().summit : land.mainCentre();
    std::array<std::vector<glm::dvec2>, sectorCount> sectors;
    for (const auto p : anchors) {
        const auto d = p - centre;
        const double turn = (std::atan2(d.y, d.x) + std::numbers::pi) / (2.0 * std::numbers::pi);
        sectors[std::min(int(turn * sectorCount), sectorCount - 1)].push_back(p);
    }
    std::size_t longest = 0;
    for (auto& sector : sectors) {
        std::stable_sort(sector.begin(), sector.end(), [&](glm::dvec2 a, glm::dvec2 b) {
            return glm::length(a - centre) < glm::length(b - centre);
        });
        longest = std::max(longest, sector.size());
    }
    std::vector<glm::dvec2> ordered;
    ordered.reserve(anchors.size());
    for (std::size_t i = 0; i < longest; ++i)
        for (const auto& sector : sectors)
            if (i < sector.size()) ordered.push_back(sector[i]);
    return ordered;
}

enum class VillageSite { Inland, River, Beach };

inline bool connectVillageSite(const Plan& plan, RoadNet& net, std::vector<Neighbourhood>& hoods,
                               std::vector<Town>& towns, glm::dvec2 anchor, glm::dvec2 site,
                               VillageSite setting = VillageSite::Inland,const SiteClearance* mask=nullptr) {
    const bool bank = setting == VillageSite::River, beach = setting == VillageSite::Beach;
    const auto& land = plan.island();
    const auto clear = [&](glm::dvec2 p, double margin) { return continentalRoadClear(plan, p, margin,mask); };
    const int hood = int(hoods.size()), town = int(towns.size());
    const auto cell = layoutAt(site);
    if (plan.metro().reserveAt(cell) != ReserveUse::None) return false;
    Rng random(rng::hash(plan.seed(), 0xC711A6E, cell.x, cell.y));
    Neighbourhood neighbourhood;
    neighbourhood.centre = site;
    neighbourhood.zone = grid::Zone::Residential;
    neighbourhood.reach = beach ? 255. : bank ? 218. : random.uniform(270.0f, 406.0f);
    neighbourhood.seaside = beach;
    neighbourhood.mediterranean = beach;
    neighbourhood.angle = std::atan2(anchor.y - site.y, anchor.x - site.x);
    neighbourhood.density = 0.76;
    neighbourhood.town = town;
    neighbourhood.village = true;


    const auto entry = site + glm::normalize(anchor - site) * std::min(neighbourhood.reach + 35., .8 * glm::distance(site, anchor));
    // Routing and corner fitting never move the two endpoints.
    if (!clear(anchor,25.) || !clear(entry,25.)) return false;
    const auto penalty = [&](glm::dvec2 p) { return clear(p, 25.0) ? 0.0 : 1000.0; };
    auto spur = routeOverLand(land, anchor, entry, penalty, 0.10, kCountryWind);
    if (!continentalPathClear(plan,spur,mask)) return false;
    hoods.push_back(neighbourhood);
    Town village;
    village.centre = site;
    village.villageEntry = spur.back();
    village.firstHood = hood;
    village.hoods = 1;
    village.continental = true;
    village.village = true;
    village.population = bank ? random.range(110, 340) : random.range(200, 1400);
    towns.push_back(std::move(village));
    net.roads.push_back({RoadKind::Arterial, kCountryWidth, 0.0, -1, false, std::move(spur), 0, town});
    net.roads.back().continental = true;
    return true;
}

inline void addRiverVillages(const Plan& plan, RoadNet& net, std::vector<Neighbourhood>& hoods,
                             std::vector<Town>& towns) {
    if (net.roads.empty()) return;
    RoadComponents network(net);
    const auto mainland = mainlandBackbone(net, network);
    const auto& land = plan.island();
    const SiteClearance mask(plan.airfields(),plan.harbours(),460.);
    std::vector<glm::dvec2> links;
    for (std::size_t i = 0; i < net.roads.size(); ++i) {
        const auto& r = net.roads[i];
        if ((r.kind != RoadKind::Arterial && r.kind != RoadKind::Collector) || r.hood >= 0 ||
            (network.root(i) != mainland && network.root(i) != network.root(0))) continue;
        for (auto p : r.pts)
            if (links.empty() || glm::distance(links.back(), p) > 360.) links.push_back(p);
    }
    const auto blocked=blockedVillageAnchors(net);
    int added = 0, attempts = 0;
    for (const auto& r : land.watershed().reaches()) {
        if (r.kind != terrain::Watercourse::River || r.from.halfWidth < 12. || r.id % 2) continue;
        const auto axis = glm::normalize(r.to.position - r.from.position);
        for (double side : {-1., 1.}) {
            const auto p = r.from.position + glm::dvec2(axis.y, -axis.x) * (side * (r.from.halfWidth + 335.));
            const auto cell = layoutAt(p);
            const auto offset = glm::abs(layoutCentre(cell) - p);
            if (std::max(offset.x, offset.y) > kLayoutSize * .5 - 315. || plan.metro().tile(cell) ||
                !continentalRoadClear(plan,p,285.,&mask) || land.massif().reserves(p,380.) || slopeAt(land,p) > .09 ||
                std::any_of(hoods.begin(), hoods.end(), [&](const auto& h) {
                    return glm::distance(p,h.centre) < h.reach + 2030.;
                })) continue;
            bool clear = true;
            for (int k = 0; k < 12; ++k) {
                const double a = k * std::numbers::pi / 6.;
                if (!continentalRoadClear(plan,p + glm::dvec2(std::cos(a),std::sin(a))*236.,55.,&mask)) { clear=false; break; }
            }
            if (!clear) continue;
            double best = 12500.;
            glm::dvec2 anchor{};
            for (auto q : links) {
                const double d = glm::distance(q,p);
                if (d >= best || d < 470. || glm::dot(q-r.from.position,p-r.from.position) < 0.) continue;
                if (blocked.contains(JunctionKey(q))) continue;
                best = d;
                anchor = q;
            }
            if (best >= 12500.) continue;
            if (++attempts > 210) return;
            if (connectVillageSite(plan,net,hoods,towns,anchor,p,VillageSite::River,&mask)) {
                if (++added >= 16) return;
                break;
            }
        }
    }
}

inline void addAirportVillages(const Plan& plan, RoadNet& net, std::vector<Neighbourhood>& hoods,
                               std::vector<Town>& towns) {
    const auto& land = plan.island();
    const SiteClearance mask(plan.airfields(),plan.harbours(),460.);
    for (const auto& field : plan.airfields()) {
        if (field.town >= 0) continue;


        const auto anchor = field.accessEnd();
        if (!continentalRoadClear(plan,anchor,35.,&mask)) continue;
        const auto base = layoutAt(anchor);
        std::vector<std::pair<double, glm::dvec2>> sites;
        for (int z = -4; z <= 4; ++z)
            for (int x = -4; x <= 4; ++x) {
                const auto cell = base + glm::ivec2(x, z);
                const auto p = layoutCentre(cell);
                const double distance = glm::distance(anchor, p);
                if (distance < 1350.0 || distance > 9300.0 || plan.metro().tile(cell) ||
                    land.massif().reserves(p, 650.0) || !continentalRoadClear(plan,p,460.,&mask) ||
                    std::any_of(hoods.begin(), hoods.end(), [&](const auto& h) {
                        return glm::distance(p, h.centre) < h.reach + 900.0;
                    })) continue;
                const double grade=slopeAt(land,p);
                if (grade<=.138) sites.emplace_back(.00005*distance + 10.*std::abs(grade-.09),p);
            }
        std::stable_sort(sites.begin(), sites.end(), [](const auto& a, const auto& b) {
            return a.first < b.first;
        });
        const std::size_t target = plan.frame().home() ? 2 : 6;
        std::vector<glm::dvec2> accepted;
        for (std::size_t i = 0; i < std::min(sites.size(), target * 6); ++i) {
            const auto site = sites[i].second;
            if (std::any_of(accepted.begin(), accepted.end(), [&](glm::dvec2 p) { return glm::distance(site, p) < 2250.0; }))
                continue;
            if (connectVillageSite(plan, net, hoods, towns, anchor,site,VillageSite::Inland,&mask)) accepted.push_back(site);
            if (accepted.size() >= target) break;
        }
    }
}

inline void addContinentalVillages(const Plan& plan, RoadNet& net,
                                  std::vector<Neighbourhood>& hoods, std::vector<Town>& towns) {
    const auto& land = plan.island();
    const SiteClearance mask(plan.airfields(),plan.harbours(),380.);
    const auto clear = [&](glm::dvec2 p,double margin) { return continentalRoadClear(plan,p,margin,&mask); };
    RoadComponents components(net);
    const auto main = mainlandBackbone(net, components);
    std::vector<glm::dvec2> anchors;
    for (std::size_t r = 0; r < net.roads.size(); ++r) {
        const auto& road = net.roads[r];
        if (!road.continental || components.root(r) != main) continue;
        double distance = 8500.0;
        for (std::size_t i = 1; i + 1 < road.pts.size(); ++i) {
            distance += glm::distance(road.pts[i - 1], road.pts[i]);
            if (distance < 15000.0 || glm::length(road.pts[i]) < 42000.0) continue;
            anchors.push_back(road.pts[i]);
            distance = 0.0;
        }
    }

    const auto blocked=blockedVillageAnchors(net);
    std::vector<glm::dvec2> villages;
    for (const auto anchor : distributeSettlementAnchors(land, anchors)) {
        if (villages.size() >= 48) break;
        if (blocked.contains(JunctionKey(anchor)) || !clear(anchor, 35.0) ||
            std::any_of(villages.begin(), villages.end(), [&](glm::dvec2 p) { return glm::distance(p, anchor) < 9500.0; }))
            continue;
        const auto base = layoutAt(anchor);
        std::vector<std::pair<double, glm::dvec2>> sites;
        for (int z = -2; z <= 2; ++z)
            for (int x = -2; x <= 2; ++x) {
                const auto cell = base + glm::ivec2(x, z);
                const auto p = layoutCentre(cell);
                const double distance = glm::distance(p, anchor);
                if (distance < 480.0 || distance > 4500.0 || plan.metro().tile(cell) ||
                    land.massif().reserves(p,580.) || !clear(p, 380.0) ||
                    std::any_of(hoods.begin(),hoods.end(),[&](const auto& h) {
                        return glm::distance(p,h.centre) < h.reach + 900.;
                    })) continue;
                const double grade=slopeAt(land,p);
                if (grade<=.14) sites.emplace_back(.00005*distance+10.*std::abs(grade-.09),p);
            }
        std::stable_sort(sites.begin(), sites.end(), [](const auto& a, const auto& b) {
            return a.first < b.first;
        });
        for (const auto& [cost, site] : sites) {
            if (!connectVillageSite(plan,net,hoods,towns,anchor,site,VillageSite::Inland,&mask)) continue;
            villages.push_back(site);
            break;
        }
    }
}

}
