#include "neighbourhood.hpp"
#include "hood_lookup.hpp"

#include "noise.hpp"
#include "rng.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <ranges>

namespace town {
namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kStep = kPi / 12.0;        
constexpr double kCandidatePitch = 480.0;
constexpr double kMaxHoodHeight = 100.0;                                     
constexpr double kMaxFieldHeight = 160.0;

double reachAt(const terrain::Island& island, const std::vector<Neighbourhood>& hoods,
               std::size_t i, glm::dvec2 p) {
    if (i == 0 && !island.planetary()) {
        const double deg = std::clamp(ringDegrees(island, p), kRingArc0, kRingArc1);
        return ringRadius(island, hoods, deg) + kPastRing;
    }
    return hoods[i].reach *
           (1.0 + 0.22 * noise::fbm(rng::hash(island.seed(), 0x2EAC, i), p / 450.0, 3));
}

}              

                                                                                             
                                                                                           
static void placeSuburbs(const terrain::Island& island, std::vector<Neighbourhood>& out) {
    Rng r(rng::hash(island.seed(), 0x5B0B));
    const glm::dvec2 b = island.beachDir();
    for (double deg = kRingArc0 + 8.0; deg <= kRingArc1 - 8.0; deg += 4.0) {
        const double a = std::atan2(b.y, b.x) + deg * kPi / 180.0;
        const glm::dvec2 c = grid::kTownCentre + (ringRadius(island, out, deg) + kPastRing + kSuburbOut) * glm::dvec2(std::cos(a), std::sin(a));
        if (std::any_of(out.begin(), out.end(), [&](const Neighbourhood& h) { return h.suburb && glm::length(c - h.centre) < kSuburbSpacing; }))
            continue;
        const double h0 = island.ground(c);
        if (island.shore(c) < 200.0 || h0 < 3.0 || h0 > kMaxHoodHeight) continue;
        double rise = 0.0;
        for (const glm::dvec2 d : {glm::dvec2(90, 0), glm::dvec2(-90, 0), glm::dvec2(0, 90), glm::dvec2(0, -90)})
            rise = std::max(rise, std::abs(island.ground(c + d) - h0));
        if (rise > 9.0) continue;
        const Region here = hoodAt(island, out, c);
        if (here.hood >= 0 || here.edge < 90.0) continue;
        Neighbourhood s;
        s.centre = c;
        s.zone = grid::Zone::Residential;
        s.suburb = true;
        s.angle = double(r.below(6)) * kStep;
        s.reach = kSuburbReach;
        out.push_back(s);
    }
}

double ringRadius(const terrain::Island& island, const std::vector<Neighbourhood>& hoods,
                  double deg) {
    const double mid = 0.5 * (kRingMinRadius + kRingMaxRadius);
    const double swing = 0.5 * (kRingMaxRadius - kRingMinRadius);
                                                                    
    const double n = 1.8 * noise::fbm(rng::hash(island.seed(), 0x2146), glm::dvec2(deg / 110.0, 0.37), 2);
    double r = mid + swing * std::clamp(n, -1.0, 1.0);
                                                                                              
                                                                                                
                  
    const glm::dvec2 b = island.beachDir();
    const double a = std::atan2(b.y, b.x) + deg * kPi / 180.0;
    const glm::dvec2 u(std::cos(a), std::sin(a));
    for (std::size_t j = 1; j < hoods.size(); ++j) {
        if (hoods[j].suburb) continue;                                                  
        const glm::dvec2 c = hoods[j].centre - grid::kTownCentre;
        const double along = glm::dot(u, c);
        if (along > 1.0) r = std::min(r, glm::dot(c, c) / (2.0 * along) - kRingClear);
    }
    return r;
}

double ringDegrees(const terrain::Island& island, glm::dvec2 p) {
    const glm::dvec2 b = island.beachDir(), d = p - grid::kTownCentre;
    const double a = std::atan2(d.y, d.x) - std::atan2(b.y, b.x);
    const double deg = a * 180.0 / kPi;
    return deg - 360.0 * std::floor(deg / 360.0);
}

double slopeAt(const terrain::Island& island, glm::dvec2 p) {
    const double h = island.groundBeforeRoadCuts(p);
    const glm::dvec2 g(island.groundBeforeRoadCuts(p + glm::dvec2(6.0, 0.0)) - h,
                       island.groundBeforeRoadCuts(p + glm::dvec2(0.0, 6.0)) - h);
    return glm::length(g) / 6.0;
}

                                                                                              
                                                                                        
                 
void pickCentres(const terrain::Island& island, std::vector<Neighbourhood>& hoods) {
    std::vector<std::pair<int, std::size_t>> sizes;                               
    for (std::size_t i = 1; i < hoods.size(); ++i) {
        const Neighbourhood& h = hoods[i];
        if (h.suburb || (h.zone != grid::Zone::Residential && h.zone != grid::Zone::Office)) continue;
        int near = 0, all = 0;
        for (int ring = 0; ring < 6; ++ring)
            for (int k = 0; k < 12; ++k) {
                const double a = (double(k) + 0.5 * ring) * kPi / 6.0, d = 40.0 + 60.0 * ring;
                const Region g = regionAt(island, hoods, h.centre + d * glm::dvec2(std::cos(a), std::sin(a)));
                const bool built = g.hood == int(i) && !g.green;
                all += built;
                near += built && ring < 2;
            }
        if (near >= 20) sizes.push_back({-all, i});
    }
    std::sort(sizes.begin(), sizes.end());
    for (std::size_t k = 0; k < sizes.size() && k < std::size_t(kCentres); ++k)
        hoods[sizes[k].second].centreReach = kCentreReach;
}

std::vector<Neighbourhood> placeNeighbourhoods(const terrain::Island& island) {
    // Mainland cities and their districts are all surveyed together by placeTowns.
    if (island.planetary()) return {};
    std::vector<Neighbourhood> out;
    const glm::dvec2 beach = island.beachDir();
    Neighbourhood down;
    down.zone = grid::Zone::Downtown;
    down.angle = std::round(std::atan2(beach.y, beach.x) / kStep) * kStep;
    down.reach = kDowntownReach;
    down.density = 0.95f;
    out.push_back(down);

                                                                    
    struct Candidate {
        glm::dvec2 pos;
        std::uint64_t order;
    };
    std::vector<Candidate> candidates;
    const int n = int(std::ceil((terrain::kIslandRadius * 1.3) / kCandidatePitch));
    for (int j = -n; j <= n; ++j)
        for (int i = -n; i <= n; ++i) {
            Rng r(rng::hash(island.seed(), 0x400D, i, j));
            const double jx = r.uniform(0.1f, 0.9f), jz = r.uniform(0.1f, 0.9f);
            candidates.push_back(
                {island.centre() + (glm::dvec2(i, j) + glm::dvec2(jx, jz)) * kCandidatePitch,
                 r.next()});
        }
    std::sort(candidates.begin(), candidates.end(),
              [](const Candidate& a, const Candidate& b) { return a.order < b.order; });

    Rng r(rng::hash(island.seed(), 0x400E));
    int offices = 0, industry = 0;
    for (const Candidate& c : candidates) {
        bool apart = true;
        for (const Neighbourhood& h : out)
            apart = apart && glm::length(c.pos - h.centre) >=
                                 (h.zone == grid::Zone::Downtown ? kDowntownSpacing : kHoodSpacing);
        if (!apart || island.homeShore(c.pos) < 300.0) continue;                                 
        const double h0 = island.ground(c.pos);
        if (h0 < 3.0 || h0 > kMaxHoodHeight) continue;
        double rise = 0.0;                              
        for (const glm::dvec2 d : {glm::dvec2(90, 0), glm::dvec2(-90, 0), glm::dvec2(0, 90),
                                   glm::dvec2(0, -90)})
            rise = std::max(rise, std::abs(island.ground(c.pos + d) - h0));
        if (rise > 7.0) continue;

        Neighbourhood h;
        h.centre = c.pos;
        h.angle = double(r.below(6)) * kStep;
        const double d = glm::length(c.pos - grid::kTownCentre);
        if (d < 1400.0 && offices < 2) {
            h.zone = grid::Zone::Office, h.reach = 360.0, h.density = 0.85f, ++offices;
        } else if (industry < 2 && r.chance(0.3f)) {
            h.zone = grid::Zone::Industrial, h.reach = 380.0, h.density = 0.7f, ++industry;
        } else {
            h.zone = grid::Zone::Residential, h.reach = 400.0, h.density = 0.85f;
        }
        out.push_back(h);
    }
    placeSuburbs(island, out);
    pickCentres(island, out);
    return out;
}

template<class Indices>
static Region classify(const terrain::Island& island, const std::vector<Neighbourhood>& hoods,
                       glm::dvec2 p,const Indices& candidates) {
                                                                                               
                                                                                         
                                                                   
    const auto nearest = [&](bool suburbs, std::size_t& near) {
        double best = std::numeric_limits<double>::max();
        near = hoods.size();
        for (const std::size_t i:candidates) {
            if (hoods[i].suburb != suburbs) continue;
            const double d = glm::length(p - hoods[i].centre);
            if (d < best) best = d, near = i;
        }
        if (near == hoods.size()) return -std::numeric_limits<double>::max();
        double edge = reachAt(island, hoods, near, p) - best;
                                                                                           
                                                                                          
        if (edge <= 0.0) return edge;
        const glm::dvec2 a = hoods[near].centre;
        for (const std::size_t j:candidates) {
            if (j == near || hoods[j].suburb != suburbs || hoods[j].sharesGrid(hoods[near])) continue;
            const glm::dvec2 b = hoods[j].centre, ab = b - a;
            const double skip = 2.0 * (edge + best);
            if (glm::dot(ab, ab) > skip * skip) continue;
            const double dj = glm::length(p - b);
            edge = std::min(edge, (dj * dj - best * best) / (2.0 * glm::length(ab)));
        }
        return edge;
    };
    std::size_t near = 0;
    double edge = nearest(false, near);
    if (edge < 0.0) {                                                               
        std::size_t s = 0;
        const double se = std::min(nearest(true, s), -edge);
        if (se >= 0.0) near = s, edge = se;
        else edge = std::max(edge, se);
    }
    Region out;
    out.hood = edge >= 0.0 ? int(near) : -1;
    const bool waterfront = out.hood >= 0 && hoods[near].archipelago;
    out.edge = std::min(std::abs(edge), island.shore(p) - (waterfront ? 0.0 : kBeachBelt));
    out.green = out.edge < kGreenbelt;
    return out;
}

Region hoodAt(const terrain::Island& island,const std::vector<Neighbourhood>& hoods,glm::dvec2 p) {
    return classify(island,hoods,p,std::views::iota(std::size_t{0},hoods.size()));
}

HoodLookup::HoodLookup(const terrain::Island& land,const std::vector<Neighbourhood>& hoods)
    : land_(land),hoods_(hoods) {
    const auto visit=[&](glm::dvec2 centre,double extent,auto action) {
        const auto lo=bin(centre-extent),hi=bin(centre+extent);
        for (int z=lo.y;z<=hi.y;++z) for (int x=lo.x;x<=hi.x;++x) action(grid::pack(x,z));
    };
    double radius=kRingMaxRadius+kPastRing;
    for (std::size_t i=0;i<hoods.size();++i) {
        const double reach=i || land.planetary() ? 1.5*hoods[i].reach : kRingMaxRadius+kPastRing;
        radius=std::max(radius,reach);
        visit(hoods[i].centre,reach,[&](auto key){bins_.try_emplace(key);});
    }
    // A winning centre is within R of the point. Its boundary can be
    // clipped by another centre up to 2R farther away. Include those
    // neighbours in original order so ties and seeded radii are unchanged.
    for (std::size_t i=0;i<hoods.size();++i)
        visit(hoods[i].centre,3.*radius,[&](auto key) {
            if (const auto it=bins_.find(key);it!=bins_.end()) it->second.push_back(i);
        });
}

int HoodLookup::owner(glm::dvec2 p,bool includeGreen) const {
    const auto key=bin(p);
    const auto it=bins_.find(grid::pack(key.x,key.y));
    if (it==bins_.end()) return -1;
    const auto result=classify(land_,hoods_,p,it->second);
    return !includeGreen && result.green ? -1 : result.hood;
}

Region regionAt(const terrain::Island& island, const std::vector<Neighbourhood>& hoods,
                glm::dvec2 p) {
    Region out = hoodAt(island, hoods, p);
    if (!out.green && out.hood < 0 && island.groundBeforeRoadCuts(p) > kMaxFieldHeight) out.green = true;
    if (!out.green && slopeAt(island, p) > kMaxBuildSlope) out.green = true;
    return out;
}

}                   
