#include "towns.hpp"

#include "roads.hpp"
#include "route.hpp"
#include "rng.hpp"

#include <algorithm>
#include <cmath>

namespace town {
namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kStep = kPi / 12.0;  // street frames turn in 15° steps
constexpr double kSitePitch = 1100.0;
constexpr double kRouteClear = 800.0;  // m from a site to the roads already routed
constexpr double kTownClear = 1500.0;  // m from a site to the neighbourhoods so far

// Dry, low and level enough round p for a neighbourhood (`span` m each way).
bool gentle(const terrain::Island& island, glm::dvec2 p, double span, double rise) {
    const terrain::Sample s = island.sample(p);
    if (s.shore < 350.0 || s.height < 3.0 || s.height > 90.0) return false;
    if (s.weight[std::size_t(terrain::Landscape::Mountains)] > 0.25) return false;
    for (int k = 0; k < 8; ++k) {
        const double a = k * kPi / 4.0;
        if (std::abs(island.height(p + span * glm::dvec2(std::cos(a), std::sin(a))) - s.height) > rise) return false;
    }
    return true;
}

// m from p to the nearest neighbourhood centre so far.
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

}  // namespace

std::vector<Town> placeTowns(const terrain::Island& island, std::vector<Neighbourhood>& hoods) {
    std::vector<Town> towns(1);
    towns[0].hoods = int(hoods.size());

    struct Candidate {
        glm::dvec2 pos;
        std::uint64_t order;
    };
    std::vector<Candidate> candidates;
    const int n = int(std::ceil(kTownMax / kSitePitch));
    for (int j = -n; j <= n; ++j)
        for (int i = -n; i <= n; ++i) {
            Rng r(rng::hash(island.seed(), 0x7055, i, j));
            const glm::dvec2 p = grid::kTownCentre + (glm::dvec2(i, j) + glm::dvec2(r.uniform(0.1f, 0.9f), r.uniform(0.1f, 0.9f))) * kSitePitch;
            const double d = glm::length(p - grid::kTownCentre);
            if (d >= kTownMin && d <= kTownMax) candidates.push_back({p, r.next()});
        }
    std::sort(candidates.begin(), candidates.end(), [](const Candidate& a, const Candidate& b) { return a.order < b.order; });

    // Extra cost per metre through any neighbourhood: the roads go round them.
    const auto penalty = [&](glm::dvec2 p) { return hoodAt(island, hoods, p).hood >= 0 ? 2.0 : 0.0; };
    for (const Candidate& c : candidates) {
        if (int(towns.size()) > kTowns) break;
        bool apart = true;
        for (std::size_t t = 1; t < towns.size(); ++t) apart = apart && glm::length(c.pos - towns[t].centre) >= kTownSpacing;
        if (!apart || hoodDistance(hoods, c.pos) < kTownClear || !gentle(island, c.pos, 150.0, 9.0) ||
            routeDistance(towns, c.pos) < kRouteClear)
            continue;
        int linked = 0;  // the nearest town so far
        for (std::size_t t = 1; t < towns.size(); ++t)
            if (glm::length(c.pos - towns[t].centre) < glm::length(c.pos - towns[std::size_t(linked)].centre)) linked = int(t);
        Town town;
        town.centre = c.pos;
        town.linkedTo = linked;
        town.route = routeOverLand(island, towns[std::size_t(linked)].centre, c.pos, penalty);
        if (town.route.empty()) continue;
        town.firstHood = int(hoods.size());

        Rng r(rng::hash(island.seed(), 0x7056, towns.size()));
        const bool village = towns.size() > 2 && r.chance(0.5f);
        Neighbourhood h;
        h.centre = c.pos;
        h.zone = grid::Zone::Residential;
        h.angle = double(r.below(6)) * kStep;
        h.reach = village ? 260.0 : 330.0;
        h.density = village ? 0.7f : 0.85f;
        h.centreReach = village ? 0.0 : kCentreReach;
        h.town = int(towns.size());
        hoods.push_back(h);
        // A town's other neighbourhoods round it, where the land allows.
        const int extra = village ? 0 : 1 + int(r.below(2));
        const double turn = r.uniform(0.0f, 6.2831853f);
        for (int k = 0; k < 6 && int(hoods.size()) - town.firstHood < 1 + extra; ++k) {
            const double a = turn + k * kPi / 3.0;
            Neighbourhood o = h;
            o.centre = c.pos + 620.0 * glm::dvec2(std::cos(a), std::sin(a));
            if (hoodDistance(hoods, o.centre) < kHoodSpacing || !gentle(island, o.centre, 90.0, 7.0)) continue;
            o.angle = double(r.below(6)) * kStep;
            o.reach = 330.0;
            o.centreReach = 0.0;
            o.zone = r.chance(0.3f) ? grid::Zone::Industrial : grid::Zone::Residential;
            o.density = o.zone == grid::Zone::Industrial ? 0.7f : 0.85f;
            hoods.push_back(o);
        }
        town.hoods = int(hoods.size()) - town.firstHood;
        towns.push_back(std::move(town));
    }
    return towns;
}

}  // namespace town
