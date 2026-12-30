#include "airfields.hpp"
#include "backcountry_bases.hpp"

#include "grid.hpp"
#include "rng.hpp"
#include "roads.hpp"
#include "terrain_outer.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>

namespace town {

terrain::Pad Airfield::pad() const {
    const double v0 = padFront(), v1 = apronTo() + kPadBack;
    return {at(0.0, (v0 + v1) * 0.5), along, {length * 0.5 + kPadEnd, (v1 - v0) * 0.5}, height, 80.0};
}

terrain::Pad Airfield::crossPad() const {
    return {at((hub::left+hub::right)*.5,0.), side,
            {hub::halfLength+kPadEnd,(hub::right-hub::left)*.5}, height, 80.};
}

bool Airfield::covers(glm::dvec2 p, double margin) const {
    const glm::dvec2 q = local(p);
    return (std::abs(q.x) <= length * 0.5 + kPadEnd + margin && q.y >= padFront() - margin &&
            q.y <= apronTo() + kPadBack + margin) || onCrossPad(q,margin);
}

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr int kHeadings = 12;                      
constexpr double kRouteClear = 110.0;                                                        
constexpr int kMostSites = 500;
constexpr double kApart = 8000.0;                        

struct Site {
    glm::dvec2 pos;
    std::uint64_t order;
};

double routeDistance(const std::vector<Town>& towns, glm::dvec2 p, glm::dvec2* nearest = nullptr) {
    double d = std::numeric_limits<double>::max();
    for (const Town& t : towns) {
        if (t.bridged) {
            const double e = segmentDistance(p, t.bridgeA, t.bridgeB);
            if (e < d && nearest) *nearest = t.bridgeA;
            d = std::min(d, e);
        }
        for (std::size_t k = 1; k < t.route.size(); ++k) {
            const double e = segmentDistance(p, t.route[k - 1], t.route[k]);
            if (e < d && nearest) *nearest = t.route[k];
            d = std::min(d, e);
        }
    }
    return d;
}

                                                                                             
template <typename F>
bool eachSample(const Airfield& a, F&& f) {
    const double half = a.length * 0.5 + kPadEnd;
    const int n = int(std::ceil(2.0 * half / 100.0));
    for (const double v : {a.padFront(), 0.0, (a.apronFrom() + a.apronTo()) * 0.5, a.apronTo() + kPadBack})
        for (int i = 0; i <= n; ++i)
            if (!f(a.at(-half + 2.0 * half * i / n, v), v)) return false;
    if (a.widebodyAirport()) {
        // Sample both the taxiway and the runway reserves, including the
        // four approaches, before committing to this heading and elevation.
        for (int i=0;i<=n;++i)
            if (!f(a.at(-half+2.*half*i/n,hub::taxiV*.65),hub::taxiV*.65)) return false;
        const double end=hub::halfLength+kPadEnd;
        const int steps=int(std::ceil(end/50.));
        for (double u : {hub::left,hub::crossU,hub::crossU+85.,hub::taxiU,hub::right})
            for (int i=0;i<=steps;++i) {
                const double v=-end+2.*end*i/steps;
                if (!f(a.at(u,v),v)) return false;
            }
    }
    return true;
}

                                                                                            
                                  
double rise(const terrain::Island& island, const Airfield& a, bool far, double limit, double& mean) {
    double lo = 1e18, hi = -1e18, sum = 0.0;
    int n = 0;
    const bool ok = eachSample(a, [&](glm::dvec2 p, double) {
        const terrain::Sample s = island.sample(p);
        if (island.massif().reserves(p, 80.0) || island.reservesWater(p, 55.0) ||
            s.shore < 150.0 || (island.farShore(p) > 0.0) != far) return false;
        lo = std::min(lo, s.height), hi = std::max(hi, s.height), sum += s.height, ++n;
        return hi - lo <= limit;
    });
    mean = n > 0 ? sum / n : 0.0;
    return ok ? hi - lo : std::numeric_limits<double>::infinity();
}

}              

bool backcountry::survey(const terrain::Island& land, Airfield& a) {
    double height=0.;
    if (rise(land,a,false,15.,height)>15.) return false;
    a.height=std::max(3.,height);
    return true;
}

std::vector<Airfield> placeAirfields(terrain::Island& island, const std::vector<Neighbourhood>& hoods,
                                     const std::vector<Town>& towns, bool home) {
    std::vector<Airfield> out;
                                                           
    const auto place = [&](bool military, int town, double lo, double hi, double customPitch = 0.0,
                           double spacing = kApart, double civilianLength = kStripLength, double roadReach = 3900.) {
        const bool hub = !military && civilianLength > kStripLength;
        const glm::dvec2 centre = towns[std::size_t(town)].centre;
        const bool far = towns[std::size_t(town)].far;
        const double pitch = customPitch > 0.0 ? customPitch : town == 0 ? 800.0 : 550.0;
        std::vector<Site> sites;
        const int n = int(std::ceil(hi / pitch));
        for (int j = -n; j <= n; ++j)
            for (int i = -n; i <= n; ++i) {
                const std::uint64_t salt = military ? 0xA1BA5Eu : 0xA125u;
                Rng r(town == 0 ? rng::hash(island.seed(), salt, i, j) : rng::hash(island.seed(), salt, town, i, j));
                const glm::dvec2 p = centre + (glm::dvec2(i, j) + glm::dvec2(r.uniform(0.1f, 0.9f), r.uniform(0.1f, 0.9f))) * pitch;
                const double d = glm::length(p - centre);
                if (d < lo || d > hi) continue;
                sites.push_back({p, r.next()});
            }
        std::sort(sites.begin(), sites.end(), [](const Site& a, const Site& b) { return a.order < b.order; });

        Airfield best;
        double bestRise = hub ? 48. : customPitch > 0. ? (military ? 24. : 17.) : (military ? 14. : 10.);
        const double good = hub ? 16. : military ? 7. : 5.;
        int tried = 0;
        for (const Site& s : sites) {
            if (tried >= kMostSites || bestRise <= good) break;
            Airfield a;
            a.military = military, a.town = town;
            a.length = military ? kBaseLength : civilianLength;
            a.width = hub ? kHubWidth : military ? kBaseWidth : kStripWidth;
            const double reach = a.length * 0.5 + kPadEnd + 300.0;
            const terrain::Sample here = island.sample(s.pos);
            if (here.shore < (hub ? 380. : reach * .5) || here.height < 4.0 || here.height > 150.0 || (island.farShore(s.pos) > 0.0) != far) continue;
            if (here.weight[std::size_t(terrain::Landscape::Mountains)] > 0.2) continue;
            bool clear = true;
            for (const Neighbourhood& h : hoods) clear = clear && glm::length(s.pos - h.centre) > h.reach + (hub ? 440. : reach) + 200.0;
            for (const Town& t : towns) clear = clear && (!t.city || glm::length(s.pos - t.centre) > kBaseFrom);
            for (const Airfield& o : out) clear = clear && glm::length(s.pos - o.centre) > (military && o.military ? kApart : spacing);
            if (!clear) continue;
            glm::dvec2 road{0.0};
            const double toRoad = routeDistance(towns, s.pos, &road);
            if (toRoad > (hub ? roadReach : 2500.) || toRoad < (hub ? 405. : reach * .3)) continue;
            ++tried;
            const double turn = double(Rng(s.order).below(kHeadings)) * kPi / kHeadings;
            for (int k = 0; k < kHeadings; ++k) {
                const double angle = turn + k * kPi / kHeadings;
                a.centre = s.pos, a.along = {std::cos(angle), std::sin(angle)};
                a.side = {-a.along.y, a.along.x};
                if (glm::dot(road - s.pos, a.side) < 0.0) a.side = -a.side;                             
                // Check the long runway as an oriented pad. A circular
                // exclusion would reject parallel sites beside a town.
                if (hub && std::any_of(hoods.begin(), hoods.end(), [&](const auto& hood) {
                    return a.covers(hood.centre, hood.reach + 200.);
                })) continue;
                double mean = 0.0;
                const double r = rise(island, a, far, bestRise, mean);
                if (r >= bestRise) continue;
                if (hub && std::abs(island.ground(a.at(kGateU, a.apronTo() + 100.)) - mean) > 10.) continue;
                const bool apart = eachSample(a, [&](glm::dvec2 p, double) { return routeDistance(towns, p) > kRouteClear; });
                if (!apart) continue;
                a.height = std::max(mean, 3.0);
                best = a, bestRise = r;
            }
        }
        if (best.height <= 0.0) return;
        island.level(best.pad());
        if (best.widebodyAirport()) island.level(best.crossPad());
        out.push_back(best);
    };
    place(false, 0, kStripFrom, kStripTo);
    if (out.empty()) place(false,0,kStripFrom,kStripTo,270.);
    const auto big = std::find_if(towns.begin(), towns.end(), [](const Town& t) { return t.city && !t.far; });
    const auto bases = [&] { return std::count_if(out.begin(), out.end(), [](const Airfield& a) { return a.military; }); };
    if (big != towns.end()) place(true, int(big - towns.begin()), kBaseFrom, kBaseTo);
    if (big!=towns.end() && !bases()) place(true,int(big-towns.begin()),kBaseFrom,kBaseTo,310.);
    for (std::size_t t = 0; t < towns.size() && bases() < kRegionalBases; ++t) {
        const Town& o = towns[t];
        if (!o.city || o.twin || towns.begin() + std::ptrdiff_t(t) == big) continue;
        place(true, int(t), kBaseFrom, kBaseTo);
    }
                                                                                              
    for (int attempt = 0; attempt < kRegionalBases && bases() < kRegionalBases; ++attempt) {
        const auto before = bases();
        place(true, 0, kBaseFrom, 29000.0, 1150.0);
        if (bases() == before) break;
    }
    for (std::size_t t = 1; t < towns.size(); ++t) {                                             
        const Town& o = towns[t];
        if (o.village || o.twin || o.route.empty() || towns.begin() + std::ptrdiff_t(t) == big) continue;
        if (rng::hash(island.seed(), 0xA1C, t) % 100 < (o.city ? kCityStrip : kTownStrip)) place(false, int(t), kNearFrom, kNearTo);
    }
    const std::size_t extraFrom = out.size();
    constexpr double kLocalSpacing = 4400.0;
    for (std::size_t t = 0; t < towns.size() && out.size() < extraFrom + kExtraCivilianStrips; ++t) {
        if (towns[t].village || towns[t].twin) continue;
        if (std::any_of(out.begin(), out.end(), [t](const Airfield& a) { return !a.military && std::size_t(a.town) == t; })) continue;
        place(false, int(t), kNearFrom, 11500.0, 950.0, kLocalSpacing);
    }
    while (out.size() < extraFrom + kExtraCivilianStrips) {
        const auto before = out.size();
        place(false, 0, kNearFrom, 31000.0, 1000.0, kLocalSpacing);
        if (out.size() == before) break;
    }
    if (out.size() > extraFrom) out[extraFrom].businessJet = true;
    else if (const auto civilian = std::find_if(out.begin(), out.end(), [](const Airfield& a) { return !a.military; });
             civilian != out.end()) civilian->businessJet = true;
    if (home) {
        // Keep existing strips. Try to flank a populated hillside with
        // two more level, road-connected bases before generating roads.
        std::vector<std::pair<double,int>> ranked;
        for (int i=1;i<int(towns.size());++i) {
            const auto& t=towns[i];
            if (t.village || t.twin || t.far || t.route.empty()) continue;
            const auto at=t.centre;
            double lo=island.ground(at),hi=lo;
            for (int k=0;k<16;++k) {
                const double a=k*kPi/8.;
                const auto p=at+850.*glm::dvec2(std::cos(a),std::sin(a));
                const auto h=island.ground(p);
                if (h>0.) lo=std::min(lo,h),hi=std::max(hi,h);
            }
            ranked.emplace_back(-(hi-lo+(t.city ? 55. : 0.)),i);
        }
        std::sort(ranked.begin(),ranked.end());
        for (auto [score,i]:ranked) {
            while (bases()<kMilitaryBases) {
                const auto before=out.size();
                place(true,i,kBaseFrom,12500.,790.,kLocalSpacing);
                if (out.size()==before) break;
            }
            if (bases()>=kMilitaryBases) break;
        }
    }
    // Reserve the largest aprons after the established airstrips and bases.
    // Prefer a road-facing site on the home side of the water.
    const auto nearby = [&](double length) {
        const auto before = out.size();
        for (double range : {12000., 20000., 33000.}) {
            place(false, 0, kStripFrom, range, range / 23., kLocalSpacing, length);
            if (out.size() > before) return;
        }
        // Some coastlines leave only a handful of road corridors. Allow
        // a longer access road while retaining the same grade and water tests.
        place(false, 0, kStripFrom, 49000., 1050., kLocalSpacing, length, 9000.);
    };
    nearby(kHubLength);
    nearby(3200.);
    if (home) place(false, 0, 13000., 35000., 1100., 6500., kHubLength);
    return out;
}

namespace {

std::optional<Airfield> findIslandAirfield(const terrain::Island& land, grid::Bounds bounds, glm::ivec2 cell, glm::dvec2 centre) {
    if (land.shore(centre) < 1800.0) return {};
    Rng random(rng::hash(land.seed(), 0xA721, cell.x, cell.y));
    const double heading = random.uniform(0.0f, float(kPi));


    for (int ring = 0; ring <= 6; ++ring)
        for (int z = -ring; z <= ring; ++z)
            for (int x = -ring; x <= ring; ++x) {
                if (std::max(std::abs(x), std::abs(z)) != ring) continue;
                const auto p = centre + glm::dvec2(x, z) * 1700.0;
                if (!bounds.contains(grid::cellAt(p.x, p.y)) || land.shore(p) < 1800.0) continue;
                for (int k = 0; k < kHeadings; ++k) {
                    const double a = heading + k * kPi / kHeadings;
                    Airfield strip;
                    strip.centre = p;
                    strip.town = -1;
                    strip.along = {std::cos(a), std::sin(a)};
                    strip.side = {-strip.along.y, strip.along.x};
                    const auto end = strip.accessEnd();
                    if (!bounds.contains(grid::cellAt(end.x, end.y)) || land.shore(end) < 250.0 ||
                        land.reservesWater(end, 50.0)) continue;
                    double height = 0.0;
                    if (rise(land, strip, false, 12.0, height) > 12.0 ||
                        std::abs(land.ground(end) - height) > 25.0) continue;
                    strip.height = std::max(3.0, height);
                    return strip;
                }
            }
    return {};
}



void distantAirfields(std::vector<Airfield>& out, terrain::Island& land, grid::Bounds bounds) {
    const auto inland = -land.beachDir();
    const glm::dvec2 across(-inland.y,inland.x);
    for (int sector=0;sector<18;++sector) {
        Rng r(rng::hash(land.seed(),0xD157,sector));
        for (int trial=0;trial<20;++trial) {
            const double a = (sector/2 + r.uniform(-.27f,.27f)) * (2.*kPi / 6.);
            const double t = r.uniform(.4f,.82f);
            glm::dvec2 site = sector%2 ? glm::dvec2(-1740000.+1210000.*t*std::cos(a),135000.+930000.*t*std::sin(a))
                                       : glm::dvec2(2190000.+1750000.*t*std::cos(a),1390000.*t*std::sin(a));
            if (sector==12 || sector==13) site=terrain::outer::chainCentre(land.seed(),sector-12,(5+trial)%11);
            if (sector>=14) {
                // One additional destination on each side of the branch
                // strait. Keep a useful overland distance to the next strip.
                const bool west=sector%2;
                const double u=r.uniform(2100000.f,west ? 2680000.f : 3160000.f);
                const double v=r.uniform(255000.f,west ? 680000.f : 940000.f);
                site={west ? -u : u,(west ? 135000. : -98000.)+(sector<16 ? -v : v)};
                if (terrain::outer::landmass(land.seed(),site)!=(west ? 3 : 0)+(sector<16 ? 1 : 2)) continue;
                const auto target=land.planetary() ? terrain::outer::chartPoint(site,true) : site;
                const auto p=land.mainCentre()+target.x*inland+target.y*across;
                if (land.shore(p)<42000. || std::any_of(out.begin(),out.end(),[&](const auto& a) {
                    return glm::distance(p,a.centre)<195000.;
                })) continue;
            }
            if (land.planetary()) site=terrain::outer::chartPoint(site,true);
            const auto centre = land.mainCentre()+site.x*inland+site.y*across;
            if (auto strip = findIslandAirfield(land,bounds,{sector,trial},centre)) {
                land.level(strip->pad());
                out.push_back(*strip);
                break;
            }
        }
    }
}

}

std::vector<Airfield> placeContinentalAirfields(terrain::Island& island, grid::Bounds bounds, bool scatteredIslands) {
    std::vector<Airfield> out;
                                                                                    
                                                                                          
    if (scatteredIslands) {
        constexpr int reach = 4;
        for (int z = -reach; z <= reach; ++z)
            for (int x = -reach; x <= reach; ++x)
                if (auto strip = findIslandAirfield(island, bounds, {x, z},terrain::outer::centre(island.seed(),{x,z}))) {
                    island.level(strip->pad());
                    out.push_back(*strip);
                }
        return out;
    }
    constexpr double pitch = 42000.0;
    constexpr int reach = 12;
    for (int z = -reach; z <= reach; ++z)
        for (int x = -reach; x <= reach; ++x) {
            Rng r(rng::hash(island.seed(), 0xA721, x, z));
            for (int n = 0; n < 7; ++n) {
                const glm::dvec2 p = (glm::dvec2(x, z) + glm::dvec2(r.uniform(.18f, .82f), r.uniform(.18f, .82f))) * pitch;
                if (glm::length(p) < 80000.0 || !bounds.contains(grid::cellAt(p.x, p.y)) ||
                    island.shore(p) < 1800.0) continue;
                Airfield strip;
                strip.centre = p;
                strip.town = -1;
                const double a = r.uniform(0.0f, float(kPi));
                strip.along = {std::cos(a), std::sin(a)};
                strip.side = {-strip.along.y, strip.along.x};
                double height = 0.0;
                if (rise(island, strip, false, 12.0, height) > 12.0) continue;
                strip.height = std::max(3.0, height);
                island.level(strip.pad());
                out.push_back(strip);
                break;
            }
        }
    distantAirfields(out,island,bounds);
    return out;
}

}                   
