#include "airfields.hpp"

#include "grid.hpp"
#include "rng.hpp"
#include "roads.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace town {

terrain::Pad Airfield::pad() const {
    const double v0 = -width * 0.5 - kPadSide, v1 = apronTo() + kPadBack;
    return {at(0.0, (v0 + v1) * 0.5), along, {length * 0.5 + kPadEnd, (v1 - v0) * 0.5}, height, 80.0};
}

bool Airfield::covers(glm::dvec2 p, double margin) const {
    const glm::dvec2 q = local(p);
    return std::abs(q.x) <= length * 0.5 + kPadEnd + margin && q.y >= -width * 0.5 - kPadSide - margin &&
           q.y <= apronTo() + kPadBack + margin;
}

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr int kHeadings = 12;          // 15° apart
constexpr double kRouteClear = 110.0;  // m from the pad's edge rows to a route between towns
constexpr int kMostSites = 500;

struct Site {
    glm::dvec2 pos;
    std::uint64_t order;
};

double routeDistance(const std::vector<Town>& towns, glm::dvec2 p, glm::dvec2* nearest = nullptr) {
    double d = std::numeric_limits<double>::max();
    for (const Town& t : towns)
        for (std::size_t k = 1; k < t.route.size(); ++k) {
            const double e = segmentDistance(p, t.route[k - 1], t.route[k]);
            if (e < d && nearest) *nearest = t.route[k];
            d = std::min(d, e);
        }
    return d;
}

// The pad's sample rows: its far edge, the runway, the apron and its back edge, every 100 m.
template <typename F>
bool eachSample(const Airfield& a, F&& f) {
    const double half = a.length * 0.5 + kPadEnd;
    const int n = int(std::ceil(2.0 * half / 100.0));
    for (const double v : {-a.width * 0.5 - kPadSide, 0.0, (a.apronFrom() + a.apronTo()) * 0.5, a.apronTo() + kPadBack})
        for (int i = 0; i <= n; ++i)
            if (!f(a.at(-half + 2.0 * half * i / n, v), v)) return false;
    return true;
}

// The ground's rise over the pad (infinite off the land), and its mean.
double rise(const terrain::Island& island, const Airfield& a, double limit, double& mean) {
    double lo = 1e18, hi = -1e18, sum = 0.0;
    int n = 0;
    const bool ok = eachSample(a, [&](glm::dvec2 p, double) {
        const terrain::Sample s = island.sample(p);
        if (s.shore < 150.0 || island.farShore(p) > 0.0) return false;
        lo = std::min(lo, s.height), hi = std::max(hi, s.height), sum += s.height, ++n;
        return hi - lo <= limit;
    });
    mean = n > 0 ? sum / n : 0.0;
    return ok ? hi - lo : std::numeric_limits<double>::infinity();
}

}  // namespace

std::vector<Airfield> placeAirfields(terrain::Island& island, const std::vector<Neighbourhood>& hoods,
                                     const std::vector<Town>& towns) {
    std::vector<Airfield> out;
    const auto place = [&](bool military) {
        const glm::dvec2 centre = military ? island.mainCentre() : grid::kTownCentre;
        const double lo = military ? 0.0 : kStripFrom, hi = military ? terrain::kMainlandRadius : kStripTo;
        const double pitch = military ? 1500.0 : 800.0;
        std::vector<Site> sites;
        const int n = int(std::ceil(hi / pitch));
        for (int j = -n; j <= n; ++j)
            for (int i = -n; i <= n; ++i) {
                Rng r(rng::hash(island.seed(), military ? 0xA1BA5Eu : 0xA125u, i, j));
                const glm::dvec2 p = centre + (glm::dvec2(i, j) + glm::dvec2(r.uniform(0.1f, 0.9f), r.uniform(0.1f, 0.9f))) * pitch;
                const double d = glm::length(p - centre), home = glm::length(p - grid::kTownCentre);
                if (d < lo || d > hi || (military && home < kBaseFrom)) continue;
                sites.push_back({p, r.next()});
            }
        std::sort(sites.begin(), sites.end(), [](const Site& a, const Site& b) { return a.order < b.order; });

        Airfield best;
        double bestRise = military ? 14.0 : 10.0;  // the worst taken
        const double good = military ? 7.0 : 5.0;  // the first this flat wins
        int tried = 0;
        for (const Site& s : sites) {
            if (tried >= kMostSites || bestRise <= good) break;
            Airfield a;
            a.military = military;
            a.length = military ? kBaseLength : kStripLength, a.width = military ? kBaseWidth : kStripWidth;
            const double reach = a.length * 0.5 + kPadEnd + 300.0;
            const terrain::Sample here = island.sample(s.pos);
            if (here.shore < reach * 0.5 || here.height < 4.0 || here.height > 150.0 || island.farShore(s.pos) > 0.0) continue;
            if (here.weight[std::size_t(terrain::Landscape::Mountains)] > 0.2) continue;
            bool clear = true;
            for (const Neighbourhood& h : hoods) clear = clear && glm::length(s.pos - h.centre) > h.reach + reach + 200.0;
            for (const Town& t : towns) clear = clear && (!t.city || glm::length(s.pos - t.centre) > (military ? 6000.0 : 4000.0));
            for (const Airfield& o : out) clear = clear && glm::length(s.pos - o.centre) > 8000.0;
            glm::dvec2 road{0.0};
            const double toRoad = routeDistance(towns, s.pos, &road);
            if (!clear || toRoad > 2500.0 || toRoad < reach * 0.3) continue;
            ++tried;
            const double turn = double(Rng(s.order).below(kHeadings)) * kPi / kHeadings;
            for (int k = 0; k < kHeadings; ++k) {
                const double angle = turn + k * kPi / kHeadings;
                a.centre = s.pos, a.along = {std::cos(angle), std::sin(angle)};
                a.side = {-a.along.y, a.along.x};
                if (glm::dot(road - s.pos, a.side) < 0.0) a.side = -a.side;  // the apron faces the road
                double mean = 0.0;
                const double r = rise(island, a, bestRise, mean);
                if (r >= bestRise) continue;
                const bool apart = eachSample(a, [&](glm::dvec2 p, double) { return routeDistance(towns, p) > kRouteClear; });
                if (!apart) continue;
                a.height = std::max(mean, 3.0);
                best = a, bestRise = r;
            }
        }
        if (best.height <= 0.0) return;
        island.level(best.pad());
        out.push_back(best);
    };
    place(false);
    place(true);
    return out;
}

}  // namespace town
