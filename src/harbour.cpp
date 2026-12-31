#include "harbour.hpp"
#include "province_docks.hpp"

#include "airfield_clearance.hpp"
#include "metro.hpp"
#include "continental_villages.hpp"
#include "neighbourhood.hpp"
#include "roads.hpp"
#include "route.hpp"
#include "towns.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <optional>

namespace town {
namespace {

std::vector<glm::dvec2> sampleCoast(const terrain::Island& land, glm::dvec2 centre, double radius, int samples) {
    std::vector<glm::dvec2> coast;
    for (int i = 0; i < samples; ++i) {
        const double a = 2.0 * std::numbers::pi * i / samples;
        const glm::dvec2 dir(std::cos(a), std::sin(a));
        double lo = radius * 0.4, hi = lo + radius * 0.09;
        for (; hi <= radius * 1.65 && land.shore(centre + dir * hi) >= 0.0; hi += radius * 0.09) lo = hi;
        if (hi > radius * 1.65 || land.shore(centre + dir * lo) < 0.0) continue;
        for (int j = 0; j < 17; ++j) {
            const double mid = (lo + hi) * 0.5;
            if (land.shore(centre + dir * mid) >= 0.0) lo = mid;
            else hi = mid;
        }
        coast.push_back(centre + dir * ((lo + hi) * 0.5));
    }
    return coast;
}

std::optional<Harbour> candidate(const terrain::Island& land, grid::Bounds bounds, glm::dvec2 p,
                                 HarbourKind kind, const std::vector<Neighbourhood>& hoods,
                                 const std::vector<Airfield>& airfields) {
    const auto shoreDiff = [&](glm::dvec2 d) { return land.shore(p - d) - land.shore(p + d); };
    const glm::dvec2 gradient(shoreDiff({24, 0}), shoreDiff({0, 24}));
    if (glm::length(gradient) < 5.0) return {};
    const bool terminal = kind == HarbourKind::Terminal;
    const Harbour h{kind, p, glm::normalize(gradient), terminal ? 190.0 : 79.0,
                    terminal ? 142.0 : 67.0, terminal ? 3.25 : 2.05};
    for (const double x : {-h.halfWidth, 0.0, h.halfWidth}) {
        if (land.shore(h.at(x, 100.0)) > -18.0 || land.shore(h.at(x, -h.yardDepth)) < 28.0) return {};
        for (const double z : {-h.yardDepth - 35.0, -h.yardDepth * 0.5, 0.0}) {
            const glm::dvec2 at = h.at(x, z);
            if (!bounds.contains(grid::cellAt(at.x, at.y)) || glm::length(at) < 1050.0 || land.ground(at) > 22.0 ||
                hoodAt(land, hoods, at).hood >= 0) return {};
            for (const Airfield& a : airfields)
                if (a.covers(at, 95.0)) return {};
        }
    }
    return h;
}

double approachDistance(const std::vector<Town>& towns, glm::dvec2 p) {
    double nearest = 1e5;
    for (const Town& t : towns) {
        nearest = std::min(nearest, glm::distance(p, t.centre));
        for (std::size_t k = 1; k < t.route.size(); ++k)
            nearest = std::min(nearest, segmentDistance(p, t.route[k - 1], t.route[k]));
    }
    return nearest;
}

}              

void levelHarbour(terrain::Island& land, const Harbour& h) {
    // The first overlapping pad owns the blend. Dredge below the quay
    // before levelling the yard so the beach ends underneath the wall.
    if (!h.terminal())
        land.level({h.at(0.,47.),h.along(),{79.,43.},-3.2,6.});
    land.level({h.at(0.0, -0.5 * (h.yardDepth - 4.0)), h.along(), {h.halfWidth, 0.5 * (h.yardDepth + 4.0)},
                h.deck - 0.12, 45.0});
    if (h.terminal())
        land.level({h.at(0.0, 87.0), h.along(), {h.halfWidth + 18.0, 40.0}, -12.0, 32.0});
}

std::vector<Harbour> placeHarbours(terrain::Island& land, grid::Bounds bounds, const std::vector<Neighbourhood>& hoods,
                                  const std::vector<Airfield>& airfields, const std::vector<Town>& towns,
                                  const MetroLayout& metro) {
    std::optional<terrain::Island> mainlandSurvey;
    if (land.planetary() || land.desert()) {
        mainlandSurvey=land;
        mainlandSurvey->extendMainland();
    }
    auto coast = sampleCoast(land, land.centre(), terrain::kIslandRadius, 120);
    const auto mainland = sampleCoast(land, land.mainCentre(), land.mainlandRadius(), 360);
    coast.insert(coast.end(), mainland.begin(), mainland.end());
    std::vector<glm::dvec2> docks;
    for (const auto& [key, tile] : metro.districts())
        if (tile.use == District::Docks) docks.push_back(layoutCentre(tile.cell));
    std::vector<Harbour> out;
    for (const auto kind : {HarbourKind::Terminal, HarbourKind::Marina}) {
        double best = std::numeric_limits<double>::infinity();
        std::optional<Harbour> chosen;
        for (const auto p : coast) {
            if (!out.empty() && glm::distance(out.front().shore, p) < 480.0) continue;
            const auto h = candidate(land, bounds, p, kind, hoods, airfields);
            if (!h) continue;
            if (mainlandSurvey && (!candidate(*mainlandSurvey,bounds,p,kind,hoods,airfields) ||
                mainlandSurvey->shore(h->at(0.,100.))>-18. ||
                mainlandSurvey->shore(h->at(0.,320.))>-30.)) continue;
            double nearDock = 15000.0;
            for (const auto q : docks) nearDock = std::min(nearDock, glm::distance(q, p));
            const double score = approachDistance(towns, h->gate()) + 0.23 * nearDock +
                                 42.0 * std::abs(land.ground(h->gate()) - h->deck) +
                                 (out.empty() ? 0.0 : 0.18 * glm::distance(out.front().shore, p));
            if (score < best) best = score, chosen = h;
        }
        if (chosen) out.push_back(*chosen);
    }
    for (const auto& h : out) levelHarbour(land,h);
    return out;
}



void addPortCities(terrain::Island& land, grid::Bounds bounds, const std::vector<Neighbourhood>& hoods,
                   const std::vector<Town>& towns, std::vector<Airfield>& fields, std::vector<Harbour>& ports,
                   MetroLayout& metro, RoadNet& net) {
    const auto inland = -land.beachDir();
    const glm::dvec2 side(-inland.y,inland.x);
    for (int i=0; i<2; ++i) {
        const auto centre = land.mainCentre() + (i ? -1740000. : 2190000.)*inland + (i ? 135000. : 0.)*side;
        const auto coast = sampleCoast(land,centre,i ? 1210000. : 1640000.,192);
        for (auto p : coast) {
            if (glm::dot(p-land.mainCentre(),inland)*(i ? -1. : 1.) < 1150000.) continue;
            auto h = candidate(land,bounds,p,HarbourKind::Terminal,hoods,fields);
            if (!h || land.shore(h->at(0.,900.)) > -350.) continue;
            const auto citySite = h->at(0.,-3800.);
            if (land.shore(citySite)<1300. || slopeAt(land,citySite)>.085) continue;
            Airfield a;
            a.centre=h->at(2200.,-7750.);
            a.along=h->along();
            a.side=h->sea;
            a.length=i ? 3200. : 3600.;
            a.width=60.;
            a.town=-1;
            a.businessJet=true;
            if (std::any_of(fields.begin(),fields.end(),[&](const Airfield& other) {
                return glm::distance(other.centre,a.centre)<24000.;
            })) continue;
            double lo=1e9, hi=-1e9;
            for (double u=-a.length*.5;u<=a.length*.5;u+=100.)
                for (double v : {-60.,0.,180.}) {
                    const auto q=a.at(u,v);
                    const double ground=land.ground(q);
                    lo=std::min(lo,ground);
                    hi=std::max(hi,ground);
                }
            if (lo<6. || hi-lo>48. || land.shore(a.accessEnd())<120.) continue;
            a.height=.5*(lo+hi);
            if (std::abs(a.height-land.ground(a.accessEnd()))>21.) continue;
            const auto route = [&](glm::dvec2 to) {
                return routeOverLand(land,citySite,to,[&](glm::dvec2 q){return a.covers(q,75.) ? 1.e6 : 0.;},.14);
            };
            if (std::any_of(net.roads.begin(), net.roads.end(), [&](const Road& road) {
                return crossesAirfield(a, road.pts, road.halfCorridor()+8.);
            })) continue;
            auto dock=route(h->gate()), terminal=route(a.accessEnd());
            if (dock.size()<2 || terminal.size()<2 || crossesAirfield(a,dock,32.) ||
                crossesAirfield(a,terminal,32.)) continue;
            fields.push_back(a);
            auto city=buildMetros(land,towns,bounds,fields,i ? 620000 : 810000,citySite);
            if (city.metros().empty() || city.metros().front().centre!=citySite) {
                fields.pop_back();
                continue;
            }
            land.level(a.pad());
            levelHarbour(land,*h);
            h->roadAccess=true;
            ports.push_back(*h);
            metro.append(std::move(city));
            const auto add=[&](std::vector<glm::dvec2> path) {
                Road road{RoadKind::Arterial,kCountryWidth,0.,-1,false,std::move(path)};
                road.town=-1;
                road.continental=true;
                net.roads.push_back(std::move(road));
            };
            add(std::move(dock));
            add(std::move(terminal));
            add({a.accessEnd(),a.at(kGateU,a.apronTo()+180.),a.at(kGateU,a.apronTo()+40.),a.gate()});
            break;
        }
    }
}


namespace {
// Use several cross-shore profiles, not just the centre of a straight
// quay. The wet fringe must climb out of the sandy belt within 55 m and
// the whole berth and approach channel must open into the sea.
std::optional<Harbour> cargoSite(const Plan& plan,glm::dvec2 p,double reach) {
    const auto& land=plan.island();
    const auto slope=[&](glm::dvec2 d) { return land.shore(p-d)-land.shore(p+d); };
    const glm::dvec2 g(slope({reach,0.}),slope({0.,reach}));
    if (glm::length(g)<80.) return {};
    const auto sea=glm::normalize(g);
    Harbour h{HarbourKind::Cargo,p+sea*188.,sea,432.,268.,4.2};
    for (const auto& other : plan.harbours())
        if (glm::distance(other.shore,h.shore)<6100.) return {};
    for (const auto& hood : plan.hoods())
        if (glm::distance(hood.centre,p)<hood.reach+(hood.seaside ? 2600. : 850.)) return {};
    if (glm::length(p)<3800. || plan.onAirfield(p,850.) || plan.nearRail(p,680.) ||
        plan.waterReserved(p,680.) || land.massif().reserves(p,700.)) return {};
    for (int i=-6;i<=6;++i) {
        const double x=i*72.;
        const auto back=h.at(x,-h.yardDepth);
        if (land.shore(back)<12. || land.shore(h.at(x,0.))>-65. || land.height(back)>21.) return {};
        double lo=-h.yardDepth,hi=0.;
        for (int j=0;j<7;++j) {
            const double mid=(lo+hi)*.5;
            (land.shore(h.at(x,mid))>0. ? lo : hi)=mid;
        }
        if (land.height(h.at(x,lo-55.))<2.5) return {};
        for (double z : {-h.yardDepth,-110.,70.,240.}) {
            const auto q=h.at(x,z);
            const auto tile=layoutAt(q);
            if (!plan.bounds().contains(grid::cellAt(q.x,q.y)) || plan.metro().tile(tile) ||
                !plan.metro().roadsIn(tile).empty() || plan.waterReserved(q,110.) ||
                (z>200. && land.height(q)>-8.)) return {};
        }
    }
    if (land.shore(h.gate())<32. || land.height(h.gate())>10. || land.height(h.at(0.,-380.))>16. ||
        land.height(h.at(0.,800.))>-15.) return {};
    for (const auto& road : plan.roads().roads)
        for (std::size_t k=1;k<road.pts.size();++k)
            if (segmentDistance(p,road.pts[k-1],road.pts[k])<580.) return {};
    return h;
}
}

void province::buildPorts(const Plan& plan,std::span<const Sketch> sketches,terrain::Island& land,
                          RoadNet& net,std::vector<Harbour>& ports) {
    const auto sample=[&](glm::dvec2 p,HarbourKind type) -> std::optional<Harbour> {
        if (type==HarbourKind::Cargo) return cargoSite(plan,p,310.);
        if (plan.onAirfield(p,450.) || plan.metro().tile(layoutAt(p)) || plan.waterReserved(p,210.)) return {};
        for (const auto& road:net.roads)
            for (std::size_t k=1;k<road.pts.size();++k)
                if (segmentDistance(p,road.pts[k-1],road.pts[k])<330.) return {};
        return candidate(land,plan.bounds(),p,type,plan.hoods(),plan.airfields());
    };
    for (const auto& area:sketches) littoral(plan,area,land,net,ports,sample);
}

void addCargoHarbours(const Plan& plan,terrain::Island& land,RoadNet& net,std::vector<Harbour>& ports) {
    if (net.roads.empty()) return;
    RoadComponents network(net);
    const auto main=mainlandBackbone(net,network);
    std::vector<std::size_t> connected{main,network.root(0)};
    for (const auto& field : plan.airfields())
        if (const auto root=network.rootAt(field.gate())) connected.push_back(*root);
    std::vector<glm::dvec2> links;
    for (std::size_t i=0;i<net.roads.size();++i) {
        const auto& r=net.roads[i];
        if (r.hood>=0 || r.kind!=RoadKind::Arterial || r.intercity || r.layer ||
            std::find(connected.begin(),connected.end(),network.root(i))==connected.end()) continue;
        for (const auto p : r.pts) {
            if (!links.empty() && glm::distance(p,links.back())<350.) continue;
            if (land.shore(p)<14000. && continentalRoadClear(plan,p,30.) &&
                std::none_of(plan.hoods().begin(),plan.hoods().end(),[&](const auto& hood) {
                    return glm::distance(p,hood.centre)<hood.reach+60.;
                })) links.push_back(p);
        }
    }
    auto coast=sampleCoast(land,land.mainCentre(),land.mainlandRadius(),1200);
    const auto far=sampleCoast(land,land.farCentre(),terrain::kFarIslandRadius,360);
    coast.insert(coast.end(),far.begin(),far.end());
    int added=0,attempts=0;
    for (const auto p : distributeSettlementAnchors(land,coast)) {
        auto site=cargoSite(plan,p,310.);
        if (!site) site=cargoSite(plan,p,180.);
        if (!site) continue;
        auto& h=*site;
        const auto approach=h.at(0.,-380.);
        std::optional<glm::dvec2> anchor;
        double nearest=14500.;
        for (const auto link : links) {
            const auto d=link-approach;
            const double length=glm::length(d);
            if (length<nearest && glm::dot(d,h.sea)<-.25*length)
                anchor=link,nearest=length;
        }
        if (!anchor) continue;
        if (++attempts>20) break;
        const auto clear=[&](glm::dvec2 q) {
            return !h.covers(q,30.) && continentalRoadClear(plan,q,30.) &&
                   std::none_of(plan.hoods().begin(),plan.hoods().end(),[&](const auto& hood) {
                       return glm::distance(q,hood.centre)<hood.reach+60.;
                   });
        };
        auto spur=routeOverLand(land,*anchor,approach,[&](glm::dvec2 q) { return clear(q) ? 0. : 1000.; });
        if (!continentalPathClear(plan,spur) || !std::all_of(spur.begin(),spur.end(),clear)) continue;
        spur.push_back(h.gate());
        net.roads.push_back({RoadKind::Arterial,kCountryWidth,0.,-1,false,std::move(spur),0,-1});
        net.roads.back().continental=true;
        h.roadAccess=true;
        levelHarbour(land,h);
        ports.push_back(h);
        if (++added==4) return;
    }
}

void linkHarbours(RoadNet& net, const terrain::Island& land, std::vector<Harbour>& harbours,
                  const std::vector<Airfield>& fields) {
    const auto reserved = [&](glm::dvec2 p) {
        return std::any_of(fields.begin(), fields.end(), [&](const auto& f) { return f.covers(p, 32.); });
    };
    struct Join { double distance; std::size_t road, segment; glm::dvec2 p; };
    for (Harbour& h : harbours) {
        const glm::dvec2 gate = h.gate();
        std::vector<Join> joins;
        for (std::size_t i = 0; i < net.roads.size(); ++i) {
            const Road& r = net.roads[i];
            if (r.kind == RoadKind::Highway) continue;
            Join best{7000.0, i, 0, {}};
            for (std::size_t k = 1; k < r.pts.size(); ++k) {
                const auto p = closestOnSegment(gate, r.pts[k - 1], r.pts[k]);
                const double distance = glm::distance(p, gate);
                if (distance < best.distance && distance > 12.0 && !h.covers(p) && !reserved(p))
                    best = {distance, i, k, p};
            }
            if (best.segment) joins.push_back(best);
        }
        std::stable_sort(joins.begin(), joins.end(), [](const Join& a, const Join& b) { return a.distance < b.distance; });
        for (std::size_t i = 0; i < std::min(std::size_t(12), joins.size()); ++i) {
            const Join& join = joins[i];
            auto path = routeOverLand(land, gate, join.p, [&](glm::dvec2 p) { return reserved(p) ? 1.e6 : 0.; });
            if (path.size() < 2) continue;
            auto& target = net.roads[join.road].pts;
            const auto a = target[join.segment - 1], b = target[join.segment];
            if (glm::distance(join.p, a) < 1.0) path.back() = a;
            else if (glm::distance(join.p, b) < 1.0) path.back() = b;
            if (std::any_of(fields.begin(), fields.end(), [&](const auto& field) {
                return crossesAirfield(field, path, 20.);
            })) continue;
            if (path.back() != a && path.back() != b)
                target.insert(target.begin() + std::ptrdiff_t(join.segment), join.p);
            Road road{RoadKind::Arterial, kCountryWidth, 0.0, -1, false, std::move(path)};
            road.town = -1;
            net.roads.push_back(std::move(road));
            h.roadAccess = true;
            break;
        }
    }
}

}                   
