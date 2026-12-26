                                                                               
#pragma once
#include "continental_villages.hpp"
#include "metro.hpp"
#include "roads.hpp"
#include "route.hpp"
#include "rng.hpp"
#include "towns.hpp"
#include <algorithm>

namespace town {
inline MetroLayout connectedMetro(RoadNet& net, const terrain::Island& land,
                                  const std::vector<Town>& towns, grid::Bounds bounds,
                                  const std::vector<Airfield>& fields, int population, glm::dvec2 preferred) {
    std::vector<glm::dvec2> sites;
    for (const auto& road : net.roads)
        if (road.kind == RoadKind::Highway)
            sites.insert(sites.end(), road.pts.begin(), road.pts.end());
    std::stable_sort(sites.begin(), sites.end(), [&](glm::dvec2 a, glm::dvec2 b) {
        return glm::distance(a, preferred) < glm::distance(b, preferred);
    });
    std::vector<glm::dvec2> tried;
    MetroLayout best;
    std::vector<glm::dvec2> spur;
    int score=-1;
    for (const auto anchor : sites) {
        if (tried.size() >= 24) break;
        if (std::any_of(tried.begin(), tried.end(), [&](glm::dvec2 p) { return glm::distance(p, anchor) < 2000.0; })) continue;
        tried.push_back(anchor);
        auto city = buildMetros(land, towns, bounds, fields, population, anchor);
        if (city.metros().empty()) continue;
        const auto centre = city.metros().front().centre;
        if (glm::distance(anchor, centre) > 8500.0) continue;
        std::vector<glm::dvec2> path;
        if (glm::distance(anchor, centre) >= 100.) {
            path = routeOverLand(land, anchor, centre, [](glm::dvec2) { return 0.0; },
                                 kMetroHighwayGrade, kHighwayWind);
            if (path.empty()) continue;
        }
        // Avoid pinning a large capital to a narrow strip between sea and
        // mountains. Compare connected, buildable suburban land on the fringe.
        int outer=0;
        for (const auto& [key,tile] : city.districts()) {
            const auto p=layoutCentre(tile.cell);
            if (tile.use!=District::Suburb && tile.use!=District::Upscale) continue;
            if (glm::distance(p,centre)>10000. && city.builtCoverage(p)>.5f &&
                !land.reservesWater(p,120.) && slopeAt(land,p)<.15) ++outer;
        }
        if (outer>score) {
            score=outer;
            best=std::move(city);
            spur=std::move(path);
        }
        if (population<600000 || score>=12) break;
    }
    if (!spur.empty()) {
        RoadNet::Box box{spur.front(), spur.front()};
        for (const auto p : spur) box.lo = glm::min(box.lo, p), box.hi = glm::max(box.hi, p);
        net.lo = glm::min(net.lo, box.lo), net.hi = glm::max(net.hi, box.hi);
        net.bounds.push_back(box);
        net.roads.push_back({RoadKind::Highway, kHighwayWidth, 0.0, -1, false, std::move(spur)});
        net.roads.back().town = -1;
        net.roads.back().continental = true;
    }
    return best;
}

// Keep some cities close to the highlands and use the others to serve
// distant stretches of the same connected highway network.
inline void spaceRegionalCentres(const terrain::Island& land, const MetroLayout& layout,
                                 std::vector<glm::dvec2>& candidates) {
    std::vector<glm::dvec2> selected;
    for (const auto& city : layout.metros()) selected.push_back(city.centre);
    for (std::size_t n=0; n<std::min<std::size_t>(16,candidates.size()); ++n) {
        if (n%2==1) {
            double best=0.;
            auto choice=candidates.begin()+n;
            for (auto it=choice; it!=candidates.end(); ++it) {
                double d=1e12;
                for (auto centre : selected) d=std::min(d,glm::distance(*it,centre));
                if (d<=best || land.shore(*it)<2300. || land.height(*it)>190. || slopeAt(land,*it)>.08) continue;
                best=d;
                choice=it;
            }
            std::rotate(candidates.begin()+n,choice,choice+1);
        }
        selected.push_back(candidates[n]);
    }
}

inline void addRegionalCities(MetroLayout& layout, RoadNet& net, const terrain::Island& land,
                              const std::vector<Town>& towns, grid::Bounds bounds,
                              const std::vector<Airfield>& fields, const Plan* mainland = nullptr) {
                                                                              
    for (const auto& city : layout.metros()) {
        std::vector<glm::dvec2> junctions;
        for (const auto& road : net.roads)
            if (road.kind == RoadKind::Highway || (road.kind == RoadKind::Arterial && road.hood < 0))
                junctions.insert(junctions.end(), road.pts.begin(), road.pts.end());
        std::stable_sort(junctions.begin(), junctions.end(), [&](glm::dvec2 a, glm::dvec2 b) {
            return glm::distance(a, city.centre) < glm::distance(b, city.centre);
        });
        if (junctions.empty() || glm::distance(junctions.front(), city.centre) < 100.0) continue;
        for (std::size_t j = 0; j < std::min(junctions.size(), std::size_t(8)); ++j) {
            if (glm::distance(junctions[j], city.centre) > 60000.0) break;
            auto path = routeOverLand(land, junctions[j], city.centre,
                                     [](glm::dvec2) { return 0.0; }, kMetroHighwayGrade, kHighwayWind);
            if (path.empty()) continue;
            RoadNet::Box box{path.front(), path.front()};
            for (const auto p : path) box.lo = glm::min(box.lo, p), box.hi = glm::max(box.hi, p);
            net.lo = glm::min(net.lo, box.lo), net.hi = glm::max(net.hi, box.hi);
            net.bounds.push_back(box);
            net.roads.push_back({RoadKind::Highway, kHighwayWidth, 0.0, -1, false, std::move(path)});
            net.roads.back().town = -1;
            net.roads.back().continental = true;
            break;
        }
    }
    std::vector<glm::dvec2> candidates;
    RoadComponents components(net);
    const auto backbone = mainlandBackbone(net, components);
    for (std::size_t r = 0; r < net.roads.size(); ++r) {
        const auto& road = net.roads[r];
        if (road.pts.size() < 2) continue;
        if (mainland) {
            if (!road.continental || components.root(r) != backbone || road.kind == RoadKind::Street) continue;
        } else if (road.kind != RoadKind::Highway) continue;
        double walked = 20000.0;
        for (std::size_t i = 1; i < road.pts.size(); ++i) {
            walked += glm::distance(road.pts[i - 1], road.pts[i]);
            if (walked < 24000.0) continue;
            const auto p = road.pts[i];
            if (mainland && (glm::length(p) > bounds.mapHalf() || !continentalRoadClear(*mainland, p, 60.0))) continue;
            candidates.push_back(p);
            walked = 0.0;
        }
    }
    if (mainland) {
        candidates = distributeSettlementAnchors(land, candidates);
        spaceRegionalCentres(land,layout,candidates);
    }
    for (const auto anchor : candidates) {
        if (layout.metros().size() >= 26) break;
        bool apart = true;
        for (const auto& city : layout.metros())
            apart = apart && glm::distance(anchor, city.centre) > (mainland ? 24000.0 : 18000.0);
        if (!apart) continue;
        const auto cell = grid::cellAt(anchor.x, anchor.y);
        Rng random(rng::hash(land.seed(), 0xC171E5, cell.x, cell.z));
        const bool hub = mainland && layout.metros().size()<10 &&
            std::none_of(layout.metros().begin(),layout.metros().end(),[&](const Metro& city) {
                return glm::distance(city.centre,anchor)<72000.;
            });
        const int people = (hub ? random.range(92,185) : mainland ? random.range(48,68) : random.range(8,42))*10000;
        auto city = buildMetros(land, towns, bounds, fields, people, anchor);
        if (city.metros().empty()) continue;
        const auto centre = city.metros().front().centre;
        if (glm::distance(anchor, centre) > 8500.0 ||
            (mainland && glm::length(centre) > bounds.mapHalf())) continue;
        std::vector<glm::dvec2> spur;
        if (glm::distance(anchor, centre) > 1e-6) {
            spur = routeOverLand(land, anchor, centre, [](glm::dvec2) { return 0.0; },
                                 mainland ? kRouteMaxSlope : kMetroHighwayGrade, mainland ? kCountryWind : kHighwayWind);
            if (spur.empty() || (mainland && !continentalPathClear(*mainland, spur))) continue;
        }
        const auto before = layout.metros().size();
        layout.append(std::move(city));
        if (layout.metros().size() == before || spur.empty()) continue;
        RoadNet::Box box{spur.front(), spur.front()};
        for (const auto p : spur) box.lo = glm::min(box.lo, p), box.hi = glm::max(box.hi, p);
        net.lo = glm::min(net.lo, box.lo), net.hi = glm::max(net.hi, box.hi);
        net.bounds.push_back(box);
        net.roads.push_back({mainland ? RoadKind::Arterial : RoadKind::Highway,
                             mainland ? kCountryWidth : kHighwayWidth, 0.0, -1, false, std::move(spur)});
        net.roads.back().town = -1;
        net.roads.back().continental = true;
    }
}

// Beyond the highway network, select a few established airports on each
// large landmass. Keep the remaining airstrips rural and the islands quiet.
inline void addAirportCities(const Plan& plan, MetroLayout& layout, RoadNet& net,
                             const std::vector<Town>& towns) {
    const auto& land=plan.island();
    const auto& fields=plan.airfields();
    int added[2]{};
    for (const auto& field : fields) {
        const auto anchor=field.accessEnd();
        const double along=glm::dot(anchor-land.mainCentre(),-land.beachDir());
        const int side=along<0 ? 1 : 0;
        if (field.town>=0 || field.length>kStripLength || std::abs(along)<900000. ||
            added[side]>=2 || land.shore(anchor)<18000. ||
            !continentalRoadClear(plan,anchor,40.)) continue;
        if (std::any_of(layout.metros().begin(),layout.metros().end(),[&](const Metro& city) {
                return glm::distance(city.centre,anchor)<185000.;
            })) continue;
        for (double offset : {0.,.64,-.64,1.22,-1.22}) {
            const auto dir = field.side*std::cos(offset)+field.along*std::sin(offset);
            const auto site = layoutCentre(layoutAt(anchor+dir*7900.));
            if (!continentalRoadClear(plan,site,470.) || land.height(site)>230. || slopeAt(land,site)>.09) continue;
            const auto cost=[&](glm::dvec2 p){return continentalRoadClear(plan,p,32.) ? 0. : 1000.;};
            auto road=routeOverLand(land,anchor,site,cost,kMetroArterialGrade);
            if (!continentalPathClear(plan,road)) continue;
            auto metro=buildMetros(land,towns,plan.bounds(),fields,added[side] ? 710000 : 860000,site);
            if (metro.metros().empty() || metro.metros().front().centre!=site || metro.districts().size()<50) continue;
            const auto before=layout.metros().size();
            layout.append(std::move(metro));
            if (before==layout.metros().size()) continue;
            net.roads.push_back({RoadKind::Arterial,kCountryWidth,0.,-1,false,std::move(road),0,-1});
            net.roads.back().continental=true;
            ++added[side];
            break;
        }
    }
}

} // namespace town
