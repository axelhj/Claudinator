                                                                               
#pragma once
#include "airfield_clearance.hpp"
#include "continental_villages.hpp"
#include "district_hills.hpp"
#include "metro.hpp"
#include "roads.hpp"
#include "route.hpp"
#include "rng.hpp"
#include "towns.hpp"
#include <algorithm>

namespace town {
inline bool regionalRoadClear(const std::vector<Airfield>& fields, const std::vector<glm::dvec2>& path) {
    return path.size() >= 2 && std::none_of(fields.begin(), fields.end(), [&](const Airfield& field) {
        return crossesAirfield(field, path, kHighwayWidth*.5 + 8.);
    });
}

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
            if (!regionalRoadClear(fields, path)) continue;
        }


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



inline RegionalHints spaceRegionalCentres(const Plan& plan,const MetroLayout& layout,
                                          std::vector<glm::dvec2>& candidates) {
    const auto& land=plan.island();
    RegionalHints hints{};
    std::vector<glm::dvec2> selected;
    for (const auto& city:layout.metros()) selected.push_back(city.centre);
    std::vector<HillsideSite> survey;
    if (land.planetary() && !land.jungle()) {
        survey.reserve(candidates.size());
        for (auto p:candidates) survey.push_back(HillsideSite::survey(plan,p));
    }
    for (std::size_t n=0;n<std::min(hints.size(),candidates.size());++n) {
        if (n%2==1) {
            double best=0.,hillScore=0.;
            auto choice=n,hill=n;
            for (std::size_t i=n;i<candidates.size();++i) {
                const auto p=candidates[i];
                double d=1e12;
                for (auto centre:selected) d=std::min(d,glm::distance(p,centre));
                if (n%4==3 && !survey.empty() && d>72000. && survey[i].score>0.) {
                    const double score=survey[i].score+.4*glm::smoothstep(72000.,640000.,d);
                    if (score>hillScore) hill=i,hillScore=score;
                }
                if (d<=best || land.shore(p)<2300. || land.height(p)>190. || slopeAt(land,p)>.08) continue;
                best=d,choice=i;
            }
            if (hillScore>0.) {
                choice=hill;
                hints[n]=survey[hill].point;
            }
            const auto select=[&](auto& rows) {
                std::rotate(rows.begin()+n,rows.begin()+choice,rows.begin()+choice+1);
            };
            select(candidates);
            if (!survey.empty()) select(survey);
        }
        selected.push_back(hints[n].value_or(candidates[n]));
    }
    return hints;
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
            if (!regionalRoadClear(fields, path)) continue;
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
    RegionalHints hills{};
    if (mainland) {
        candidates = distributeSettlementAnchors(land, candidates);
        hills=spaceRegionalCentres(*mainland,layout,candidates);
    }
    for (std::size_t i=0;i<candidates.size();++i) {
        const auto anchor=candidates[i];
        if (layout.metros().size() >= (land.jungle() ? 10u : 26u)) break;
        bool apart = true;
        for (const auto& city : layout.metros())
            apart = apart && glm::distance(anchor, city.centre) > (mainland ? 24000.0 : 18000.0);
        if (!apart) continue;
        const auto cell = grid::cellAt(anchor.x, anchor.y);
        Rng random(rng::hash(land.seed(), 0xC171E5, cell.x, cell.z));
        const bool hub = !land.jungle() && mainland && layout.metros().size()<10 &&
            std::none_of(layout.metros().begin(),layout.metros().end(),[&](const Metro& city) {
                return glm::distance(city.centre,anchor)<72000.;
            });
        const int people = land.jungle() ? random.range(5, 14)*1000 : (hub ? random.range(92,185) : mainland ? random.range(48,68) : random.range(8,42))*10000;
        const auto preferred=i<hills.size() ? hills[i].value_or(anchor) : anchor;
        auto city = buildMetros(land, towns, bounds, fields, people, preferred);
        if (city.metros().empty()) continue;
        const auto centre = city.metros().front().centre;
        if (glm::distance(anchor, centre) > 8500.0 ||
            (mainland && glm::length(centre) > bounds.mapHalf())) continue;
        std::vector<glm::dvec2> spur;
        if (glm::distance(anchor, centre) > 1e-6) {
            spur = routeOverLand(land, anchor, centre, [](glm::dvec2) { return 0.0; },
                                 mainland ? kRouteMaxSlope : kMetroHighwayGrade, mainland ? kCountryWind : kHighwayWind);
            if (!regionalRoadClear(fields, spur) || (mainland && !continentalPathClear(*mainland, spur))) continue;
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



inline void addMarketRoads(const Plan& plan, RoadNet& net, const Airfield& field, const Metro& city,
                           std::vector<Town>& towns, std::vector<Neighbourhood>& hoods) {
    const auto& land=plan.island();
    const auto start=field.accessEnd();
    const auto core=layoutAt(city.centre);
    Rng random(rng::hash(plan.seed(),0xCA570,core.x,core.y));
    const double phase=random.uniform(-.22f,.22f);
    const int target=random.range(10,14);
    int built=0;
    for (double angle : {1.38,-1.38,.68,-.68,0.,1.83,-1.83}) {
        if (built>=target) break;
        const auto axis=field.side*std::cos(angle+phase)+field.along*std::sin(angle+phase);
        const glm::dvec2 side(-axis.y,axis.x);
        const double bend=random.uniform(-2300.f,2300.f);
        std::vector<glm::dvec2> road{start};
        double height=land.ground(start);
        for (int i=1; i<=196; ++i) {
            const double t=double(i)/196.;
            const auto p=start+axis*(i*200.)+side*(bend*std::sin(5.*t)*t);
            if (!continentalRoadClear(plan,p,55.) ||
                std::any_of(plan.airfields().begin(), plan.airfields().end(), [&](const Airfield& site) {
                    return crossesAirfield(site,road.back(),p,16.);
                })) break;
            const double h=land.ground(p);
            if (std::abs(h-height)>18.) break;
            road.push_back(p);
            height=h;
        }
        const int before=built;
        std::size_t end=0;
        for (std::size_t j=46; j<road.size() && built<target; j+=6) {
            const auto anchor=road[j];
            if (glm::distance(anchor,city.centre)<city.radius*.85) continue;
            const double sign=random.chance(.5f) ? 1. : -1.;
            for (double offset : {1900.,-1900.,3700.,-3700.}) {
                const auto cell=layoutAt(anchor+side*(sign*offset));
                const auto site=layoutCentre(cell);
                if (plan.metro().tile(cell) || plan.metro().reserveAt(cell)!=ReserveUse::None ||
                    !continentalRoadClear(plan,site,500.) || slopeAt(land,site)>.093 ||
                    std::abs(glm::dot(site-anchor,side))<1100. ||
                    std::any_of(hoods.begin(),hoods.end(),[&](const auto& h) {
                        return glm::distance(h.centre,site)<3400.;
                    })) continue;
                if (!connectVillageSite(plan,net,hoods,towns,anchor,site)) continue;
                hoods.back().mediterranean=!land.jungle();
                ++built;
                end=j;
                j+=17;
                break;
            }
        }
        if (built==before) continue;
        road.resize(end+1);
        net.roads.push_back({RoadKind::Arterial,kCountryWidth,0.,-1,false,std::move(road),0,-1});
        net.roads.back().continental=true;
    }
}



inline void addAirportCities(const Plan& plan, MetroLayout& layout, RoadNet& net,
                             std::vector<Town>& towns, std::vector<Neighbourhood>& hoods) {
    const auto& land=plan.island();
    const auto& fields=plan.airfields();
    for (const auto& field : fields) {
        const auto gate=field.accessEnd();
        if (field.length<3000. || glm::dot(gate-land.mainCentre(),land.beachDir())<365000.) continue;
        for (const auto& city : layout.metros())
            if (glm::distance(city.centre,gate)<12000.) addMarketRoads(plan,net,field,city,towns,hoods);
    }
    int added[2]{};
    const int nearLimit=land.jungle() ? 1 : 2, farLimit=land.jungle() ? 2 : 7;

    std::vector<const Airfield*> candidates;
    for (const auto& f : fields) {
        const auto p=f.accessEnd();
        const double across=glm::dot(p-land.mainCentre(),land.beachDir());
        if (f.town>=0 || f.length>kStripLength || (across<420000. && across>-900000.) ||
            land.shore(p)<24000. || !continentalRoadClear(plan,p,40.)) continue;
        candidates.push_back(&f);
    }
    while (!candidates.empty() && (added[0]<nearLimit || added[1]<farLimit)) {
        auto choice=candidates.end();
        double best=0.;
        for (auto it=candidates.begin(); it!=candidates.end(); ++it) {
            const auto p=(*it)->accessEnd();
            const bool overseas=glm::dot(p-land.mainCentre(),land.beachDir())>0.;
            if (added[overseas]>=(overseas ? farLimit : nearLimit)) continue;
            double distance=1.e10;
            for (const auto& m : layout.metros()) distance=std::min(distance,glm::distance(m.centre,p));
            if (distance>best) { choice=it; best=distance; }
        }
        if (choice==candidates.end() || best<185000.) break;
        const auto& field=**choice;
        candidates.erase(choice);
        const auto anchor=field.accessEnd();
        const double along=glm::dot(anchor-land.mainCentre(),-land.beachDir());
        const int side=along<0 ? 1 : 0;
        constexpr std::array<int,7> population{1450000,825000,1120000,645000,1740000,690000,955000};
        const int people=land.jungle() ? 12500 : side ? population[added[side]] : added[side] ? 710000 : 860000;
        for (double offset : {0.,.64,-.64,1.22,-1.22}) {
            const auto dir = field.side*std::cos(offset)+field.along*std::sin(offset);
            const auto site = layoutCentre(layoutAt(anchor+dir*7900.));
            if (!continentalRoadClear(plan,site,470.) || land.height(site)>230. || slopeAt(land,site)>.09) continue;
            const auto cost=[&](glm::dvec2 p){return continentalRoadClear(plan,p,32.) ? 0. : 1000.;};
            auto road=routeOverLand(land,anchor,site,cost,kMetroArterialGrade);
            if (!continentalPathClear(plan,road)) continue;
            auto metro=buildMetros(land,towns,plan.bounds(),fields,people,site);
            if (metro.metros().empty() || metro.metros().front().centre!=site || metro.districts().size()<(land.jungle() ? 1u : 50u)) continue;
            const auto before=layout.metros().size();
            layout.append(std::move(metro));
            if (before==layout.metros().size()) continue;
            net.roads.push_back({RoadKind::Arterial,kCountryWidth,0.,-1,false,std::move(road),0,-1});
            net.roads.back().continental=true;
            if (side) addMarketRoads(plan,net,field,layout.metros().back(),towns,hoods);
            ++added[side];
            break;
        }
    }
}

}
