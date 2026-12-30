#include "towns.hpp"

#include "roads.hpp"
#include "planning_batch.hpp"
#include "route.hpp"
#include "rng.hpp"

#include <algorithm>
#include <cmath>

namespace town {
namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kStep = kPi / 12.0;                                    
constexpr double kSitePitch = 1100.0;                                
constexpr double kVillagePitch = 1700.0;                
constexpr double kRouteClear = 800.0;                                              
constexpr double kTownClear = 1500.0;                                               

                                                                             
bool gentle(const terrain::Island& island, glm::dvec2 p, double span, double rise, double altitude = 90.) {
    const terrain::Sample s = island.sample(p);
    if (island.massif().reserves(p, span) || island.reservesWater(p, 32.0) ||
        s.shore < 350.0 || s.height < 3.0 || s.height > altitude) return false;
    if (s.weight[std::size_t(terrain::Landscape::Mountains)] > 0.25) return false;
    for (int k = 0; k < 8; ++k) {
        const double a = k * kPi / 4.0;
        const auto edge = p + span * glm::dvec2(std::cos(a), std::sin(a));
        if (island.reservesWater(edge, 32.0) || std::abs(island.height(edge) - s.height) > rise) return false;
    }
    return true;
}

                                                       
double hoodDistance(const std::vector<Neighbourhood>& hoods, glm::dvec2 p) {
    double d = 1e18;
    for (const Neighbourhood& h : hoods) d = std::min(d, glm::length(p - h.centre));
    return d;
}

double routeDistance(const std::vector<Town>& towns, glm::dvec2 p) {
    double d = 1e18;
    for (const Town& t : towns)
        for (std::size_t k = 1; k < t.route.size(); ++k) d = std::min(d, segmentDistance(p, t.route[k - 1], t.route[k]));
    return d;
}

}              

std::vector<Town> placeTowns(const terrain::Island& island, std::vector<Neighbourhood>& hoods, int metroPopulation) {
    const bool regional = metroPopulation > 0;
    std::vector<Town> towns;
    if (!island.planetary()) {
        auto& original=towns.emplace_back();
        original.hoods=int(hoods.size());
        original.city=regional;
        original.population=regional ? metroPopulation : 95000;
    }

    struct Candidate {
        glm::dvec2 pos;
        std::uint64_t order;
        double score = 0;
    };
                                                                                            
                            
    const auto sites = [&](glm::dvec2 centre, double lo, double hi, double pitch, std::uint64_t salt, bool far) {
        std::vector<Candidate> out;
        const int n = int(std::ceil(hi / pitch));
        for (int j = -n; j <= n; ++j)
            for (int i = -n; i <= n; ++i) {
                Rng r(rng::hash(island.seed(), salt, i, j));
                const glm::dvec2 p = centre + (glm::dvec2(i, j) + glm::dvec2(r.uniform(0.1f, 0.9f), r.uniform(0.1f, 0.9f))) * pitch;
                const double d = glm::length(p - centre);
                if (d < lo || d > hi || (island.farShore(p) > 300.0) != far) continue;
                out.push_back({p, r.next()});
            }
        std::sort(out.begin(), out.end(), [](const Candidate& a, const Candidate& b) { return a.order < b.order; });
        return out;
    };

                                                                               
                                                                                                      
    HoodCoverage coverage;
    int leaving = 0;
    const auto penalty = [&](glm::dvec2 p) {
        if (!coverage.near(p)) return 0.;
        const int h = hoodAt(island, hoods, p).hood;
        return h < 0 ? 0.0 : hoods[std::size_t(h)].town == leaving ? 1.0 : 6.0;
    };

    enum class Kind { City, Town, Village };
                                                                                               
                                                
    const auto found = [&](glm::dvec2 p, bool far, Kind kind, bool twin) {
        const bool village = kind == Kind::Village, city = kind == Kind::City;
        int linked = -1;                                             
        for (std::size_t t = 0; t < towns.size(); ++t)
            if ((t == 0 ? !far : towns[t].far == far) &&
                (linked < 0 || glm::length(p - towns[t].centre) < glm::length(p - towns[std::size_t(linked)].centre)))
                linked = int(t);
        if (twin) linked = int(towns.size()) - 1;
        if (regional && linked >= 0 && glm::distance(p, towns[std::size_t(linked)].centre) > kRegionalRoadReach)
            linked = -1;
        Town town;
        town.centre = p;
        town.far = far;
        town.village = village;
        town.city = city;
        Rng people(rng::hash(island.seed(), 0x7059A, towns.size()));
        town.population = village ? people.range(200, 1900) : city ? people.range(5, regional ? 24 : 18) * 10000
                                                                    : people.range(3, 28) * 1000;
        if (island.jungle() && !village)
            town.population = city ? people.range(9, 18)*1000 : people.range(2, 7)*1000;
        town.twin = twin;
        town.linkedTo = linked;
        if (linked >= 0) {
            coverage.include(hoods);
            leaving = linked;
            town.route = routeOverLand(island, towns[std::size_t(linked)].centre, p, penalty, kRouteMaxSlope,
                                       village ? kCountryWind : kHighwayWind);
            if (town.route.empty()) {

                std::vector<std::pair<double, int>> alternatives;
                for (int i = 0; i < int(towns.size()); ++i) {
                    const double distance = glm::distance(p, towns[i].centre);
                    if (i != linked && towns[i].far == far && distance <= kRegionalRoadReach)
                        alternatives.emplace_back(distance, i);
                }
                std::sort(alternatives.begin(), alternatives.end());
                for (std::size_t k = 0; k < std::min<std::size_t>(3, alternatives.size()); ++k) {
                    leaving = alternatives[k].second;
                    town.route = routeOverLand(island, towns[leaving].centre, p, penalty, kRouteMaxSlope,
                                               village ? kCountryWind : kHighwayWind);
                    if (!town.route.empty()) { town.linkedTo = leaving; break; }
                }
                if (town.route.empty() && !regional) return false;
                if (town.route.empty()) town.linkedTo = -1;
            }
        }
        town.firstHood = int(hoods.size());

        Rng r(rng::hash(island.seed(), 0x7056, towns.size()));
        Neighbourhood h;
        h.centre = p;
        h.zone = grid::Zone::Residential;
        h.angle = double(r.below(6)) * kStep;
        h.reach = village ? r.uniform(270.0f, 412.0f) : city ? kCityReach : 330.0;
        h.density = village ? 0.7f : city ? 0.95f : 0.85f;
        h.centreReach = village ? 0.0 : city ? kCityCore : kCentreReach;
        if (city) h.zone = grid::Zone::Downtown;
        h.town = int(towns.size());
        h.village = village;
        hoods.push_back(h);
        if (village) {
            std::optional<SquareSite> square;
            if (buildStreets(island,hoods,town.firstHood,square).empty()) {
                hoods.pop_back();
                return false;
            }
        }

                                                                                      
                                                                           
        const int extra = village ? 0 : city && !island.jungle() ? 3 + int(r.below(2)) : 1 + int(r.below(2));
        double turn = r.uniform(0.0f, 6.2831853f);
        const double out = city ? 700.0 : 620.0;
        if (twin) {                                                                    
            const glm::dvec2 to = towns[std::size_t(linked)].centre - p;
            turn = std::atan2(to.y, to.x);
        }
        for (int k = 0; k < 6 && int(hoods.size()) - town.firstHood < 1 + extra; ++k) {
            const double a = turn + k * kPi / 3.0;
            Neighbourhood o = h;
            o.centre = p + out * glm::dvec2(std::cos(a), std::sin(a));
                                                                                       
            const double rise = twin && k == 0 ? 30.0 : city ? 16.0 : regional ? 12.0 : 7.0;
            if (hoodDistance(hoods, o.centre) < (twin ? 600.0 : city ? out - 1.0 : kHoodSpacing) ||
                !gentle(island, o.centre, 90.0, rise, regional ? 155. : 90.)) continue;
            o.angle = double(r.below(6)) * kStep;
            o.reach = 330.0;
            o.centreReach = 0.0;
            const int nth = int(hoods.size()) - town.firstHood;                           
            o.zone = city ? (nth == 1 ? grid::Zone::Office : nth == 2 ? grid::Zone::Industrial : grid::Zone::Residential)
                          : r.chance(0.3f) ? grid::Zone::Industrial : grid::Zone::Residential;
            o.density = o.zone == grid::Zone::Industrial ? 0.7f : 0.85f;
            hoods.push_back(o);
        }
        town.hoods = int(hoods.size()) - town.firstHood;
        towns.push_back(std::move(town));
        return true;
    };
    const auto settle = [&](std::vector<Candidate> candidates, bool far, Kind kind, int most) {
        const bool village = kind == Kind::Village, city = kind == Kind::City;
        if (village) {


            planBatch(candidates.size(), [&](std::size_t i) {
                auto& site = candidates[i];
                const auto centre = site.pos;
                for (const auto offset : {glm::dvec2(0), {360,0}, {-360,0}, {0,360}, {0,-360}}) {
                    const auto p = centre + offset;
                    if ((island.farShore(p)>300.) != far || island.shore(p)<360.) continue;
                    const auto rise = [&](glm::dvec2 v) { return island.height(p+v)-island.height(p-v); };
                    const double grade = glm::length(glm::dvec2(rise({135,0}),rise({0,135})))/270.;
                    if (grade < .042 || grade > .136 || !gentle(island,p,110.,18.,285.)) continue;
                    const double score = 1.-std::abs(grade-.093)*6.-std::abs(slopeAt(island,p)-grade)*3.;
                    if (score > site.score) site.pos = p, site.score = score;
                }
            });
            std::stable_sort(candidates.begin(),candidates.end(),[](auto a,auto b){return a.score>b.score;});
        }
        int placed = 0;
        for (const Candidate& c : candidates) {
            if (placed >= most) break;
            const double spacing = village ? kVillageSpacing : city ? kCitySpacing : kTownSpacing;
            bool apart = island.planetary() || glm::length(c.pos - towns.front().centre) >= (city ? kCityMin : 0.0);
            for (std::size_t t = island.planetary() ? 0 : 1; t < towns.size() && apart; ++t) apart = glm::length(c.pos - towns[t].centre) >= spacing;
            if (!apart || hoodDistance(hoods, c.pos) < (village ? kVillageSpacing * 0.6 : city ? 2.0 * kTownClear : kTownClear) ||
                !gentle(island, c.pos, village ? 110.0 : city ? 220.0 : 150.0,
                        village ? 18. : regional ? (city ? 18.0 : 14.0) : (city ? 12.0 : 9.0), village ? 285. : regional ? 155. : 90.) ||
                routeDistance(towns, c.pos) < (village ? kRouteClear * 0.6 : kRouteClear))
                continue;
            if (!found(c.pos, far, kind, false)) continue;
            ++placed;
                                                                                             
                                                                         
            if (regional || !city || far || placed > 1 || rng::hash(island.seed(), 0x3E7) % 100 >= kTwinChance) continue;
            const double turn = double(rng::hash(island.seed(), 0x3E8) % 360) * kPi / 180.0;
            for (int k = 0; k < 12; ++k) {
                const double a = turn + k * kPi / 6.0;
                const glm::dvec2 p = c.pos + kTwinSpacing * glm::dvec2(std::cos(a), std::sin(a));
                const glm::dvec2 gap = c.pos + (kTwinSpacing - 700.0) * glm::dvec2(std::cos(a), std::sin(a));
                if (hoodDistance(hoods, p) < kTwinSpacing * 0.5 || hoodDistance(hoods, gap) < 600.0 || !gentle(island, p, 220.0, 12.0)) continue;
                if (found(p, far, kind, true)) break;
            }
        }
    };
    const double farReach = terrain::kFarIslandRadius * 1.3, mainReach = island.mainlandRadius() * 1.25;
    settle(sites(island.mainCentre(), 0.0, mainReach, kVillagePitch, 0x705A, false), false, Kind::City, kCities);
    if (towns.empty()) {
        // Relax the grade preference only when the entire survey yielded
        // no sites. Use the same street and district generator.
        auto places=sites(island.mainCentre(),0.,mainReach,kSitePitch,0xC171,false);
        for (const auto& c:places) {
            if (island.mainShore(c.pos)>600. && !island.reservesWater(c.pos,250.) && slopeAt(island,c.pos)<.09 &&
                found(c.pos,false,Kind::City,false)) break;
        }
        if (towns.empty()) found(island.mainCentre(),false,Kind::City,false);
    }
    settle(sites(island.farCentre(), 0.0, farReach, kSitePitch, 0x7057, true), true, Kind::City, kIslandCities);
    settle(sites(island.planetary() ? island.mainCentre() : towns.front().centre, kTownMin, kTownMax, kSitePitch, 0x7055, false), false, Kind::Town, kTowns);
    auto rural = sites(island.mainCentre(),0.,mainReach,kVillagePitch,0x7058,false);


    for (const auto& arm : island.watershed().reaches()) {
        if (arm.id%13 || arm.from.halfWidth<14.) continue;
        const auto axis=glm::normalize(arm.to.position-arm.from.position);
        for (double side : {-1.,1.}) {
            const auto p=arm.from.position+glm::dvec2(-axis.y,axis.x)*side*(arm.from.halfWidth+212.);
            if (island.farShore(p)>300. || !gentle(island,p,110.,17.,240.)) continue;
            const double grade=slopeAt(island,p);
            if (grade<.025 || grade>.138) continue;
            rural.push_back({p,arm.id,1.22-std::abs(grade-.085)});
        }
    }
    settle(std::move(rural),false,Kind::Village,kVillages);
    settle(sites(island.farCentre(), 0.0, farReach, kSitePitch*.74, 0x7059, true), true, Kind::Village, kIslandVillages);

                                                                                      
    for (std::size_t h = 1; h < hoods.size(); ++h) {
        Neighbourhood& nb = hoods[h];
        if (nb.zone != grid::Zone::Residential || nb.suburb || nb.village || nb.centreReach > 0.0) continue;
        const bool city = (island.planetary() || nb.town > 0) && towns[std::size_t(nb.town)].city;

        if (regional && (island.planetary() || nb.town > 0) && rng::hash(island.seed(), nb.town, h) % 3 != 0) {
            nb.suburb = true;
            nb.reach += 55.0 + double(rng::hash(island.seed(), h, nb.town) % 108);
            continue;
        }
        nb.dense = rng::hash(island.seed(), 0xDE45, h) % 100 < (city ? 50u : 25u);
    }

    if (regional) return towns;

                                                                                                
                                       
    const glm::dvec2 d = glm::normalize(island.straitFar() - island.straitMain());
    const glm::dvec2 a = island.straitMain() - d * kBridgeLand, b = island.straitFar() + d * kBridgeLand;
    if (island.shore(a) < 50.0 || island.shore(b) < 50.0) return towns;
    std::vector<int> near, islandTowns;
    for (std::size_t t = 0; t < towns.size(); ++t) {
        if (!towns[t].far) near.push_back(int(t));
        else if (towns[t].linkedTo < 0) islandTowns.push_back(int(t));
    }
    std::stable_sort(islandTowns.begin(), islandTowns.end(), [&](int i, int j) {
        return glm::distance(towns[i].centre, b) < glm::distance(towns[j].centre, b);
    });
    Town* first = nullptr;
    std::vector<glm::dvec2> out;
    leaving = -1;
    for (std::size_t k = 0; k < islandTowns.size() && k < 5; ++k) {
        Town& target = towns[islandTowns[k]];
        out = routeOverLand(island, b + d * kBridgeLead, target.centre, penalty, kRouteMaxSlope, kHighwayWind);
        if (!out.empty()) { first = &target; break; }
    }
    if (!first) return towns;
    std::sort(near.begin(), near.end(), [&](int i, int j) {
        return glm::length(towns[std::size_t(i)].centre - a) < glm::length(towns[std::size_t(j)].centre - a);
    });
    for (std::size_t k = 0; k < near.size() && k < 5; ++k) {
        leaving = near[k];
        std::vector<glm::dvec2> in = routeOverLand(island, towns[std::size_t(near[k])].centre, a - d * kBridgeLead, penalty,
                                                   kRouteMaxSlope, kHighwayWind);
        if (in.empty()) continue;
        const int n = int(std::ceil(glm::length(b - a) / 200.0));
        for (int i = 0; i <= n; ++i) in.push_back(i == n ? b : glm::mix(a, b, double(i) / n));
        in.insert(in.end(), out.begin(), out.end());
        first->route = std::move(in);
        first->linkedTo = near[k];
        first->bridged = true, first->bridgeA = a, first->bridgeB = b;
        break;
    }
    return towns;
}

}                   
