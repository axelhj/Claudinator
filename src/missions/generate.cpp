#include "missions/generate.hpp"
#include "province_survey.hpp"
#include "kerb_spacing.hpp"

#include "rng.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <numeric>
#include <optional>
#include <utility>

namespace missions {
namespace {

                                                                                            
struct Spot {
    glm::dvec2 p{0.0}, left{0.0};
    double hw = 0.0, sw = 0.0;
    bool clear = false;                                              
    double shift=0.;
    glm::dvec2 sidewalk(double side) const {
        return p+left*(side*(hw+sw*.5))+glm::dvec2(left.y,-left.x)*shift;
    }
    glm::dvec2 kerbside(double side) const { return p + left * (side * std::max(0.0, hw - 1.8)); }
};

std::vector<Spot> roadSpots(const town::Plan& plan) {
    const auto& roads = plan.roads().roads;
    const auto key = [](glm::dvec2 p) { return std::pair{std::llround(p.x * 100.0), std::llround(p.y * 100.0)}; };
    std::map<std::pair<long long, long long>, int> through;                              
    for (const town::Road& r : roads)
        for (const glm::dvec2 p : r.pts) ++through[key(p)];
    std::vector<Spot> out;
    for (const int i : connectedRoads(plan.roads(),plan.starterTown())) {
        const town::Road& r = roads[std::size_t(i)];
        if (r.town != plan.starterTown()) continue;
        double arc=0.;
        for (std::size_t k = 1; k < r.pts.size(); ++k) {
            const glm::dvec2 a = r.pts[k - 1], b = r.pts[k];
            const double len = glm::length(b - a);
            const double begin=arc;
            arc+=len;
            if (len < 1.0) continue;
            const glm::dvec2 d = (b - a) / len;
            const bool ja = through[key(a)] > 1 || k == 1, jb = through[key(b)] > 1 || k + 1 == r.pts.size();
            for (double t = 10.0; t < len; t += 20.0) {
                const double shift=r.sidewalk>=1. ? town::clearKerbOffset(begin+t) : 0.;
                const auto along=t+shift;
                const bool clear=along>=0. && along<=len && (!ja || along>=14.) && (!jb || len-along>=14.);
                out.push_back({a + d * t, {-d.y, d.x}, r.width * 0.5, r.sidewalk,clear,shift});
            }
        }
    }
    return out;
}

                                                                      
template <class F>
std::optional<Spot> pick(Rng& r, const std::vector<Spot>& spots, F ok) {
    for (int tries = 0; tries < 600; ++tries) {
        const Spot& s = spots[r.below(std::uint32_t(spots.size()))];
        if (ok(s)) return s;
    }
    return std::nullopt;
}

double far(glm::dvec2 a, glm::dvec2 b) { return glm::length(a - b); }

}              

std::vector<int> connectedRoads(const town::RoadNet& net,int townId) {
    const auto& roads = net.roads;
    std::vector<int> parent(roads.size());
    std::iota(parent.begin(), parent.end(), 0);
    const auto find = [&](int x) {
        while (parent[std::size_t(x)] != x) x = parent[std::size_t(x)] = parent[std::size_t(parent[std::size_t(x)])];
        return x;
    };
    std::map<std::pair<long long, long long>, int> at;                                          
    for (std::size_t i = 0; i < roads.size(); ++i)
        for (const glm::dvec2 p : roads[i].pts) {
            const auto [it, fresh] = at.try_emplace({std::llround(p.x * 100.0), std::llround(p.y * 100.0)}, int(i));
            if (!fresh) parent[std::size_t(find(int(i)))] = find(it->second);
        }
    // Prefer the component with the most streets in the designated city.
    std::vector<std::pair<int,int>> size(roads.size());
    for (std::size_t i = 0; i < roads.size(); ++i) {
        auto& [home,total]=size[std::size_t(find(int(i)))];
        if (roads[i].town==townId) ++home;
        ++total;
    }
    const int best = int(std::max_element(size.begin(), size.end()) - size.begin());
    std::vector<int> out;
    for (std::size_t i = 0; i < roads.size(); ++i)
        if (find(int(i)) == best) out.push_back(int(i));
    return out;
}

std::array<int, kSeries> seriesHomes(const town::Plan& plan) {
    Rng r(rng::hash(plan.island().seed(), 0x40EE5));
                                                                                              
                       
    std::vector<double> walks(plan.hoods().size(), 0.0);
    for (const town::Road& road : plan.roads().roads)
        for (std::size_t k = 1; road.hood > 0 && road.sidewalk > 0.0 && k < road.pts.size(); ++k)
            walks[std::size_t(road.hood)] += glm::length(road.pts[k] - road.pts[k - 1]);
    const int downtown=plan.towns()[plan.starterTown()].firstHood;
    std::vector<int> others;
    for (int i = 1; i < int(plan.hoods().size()); ++i)
        if (walks[std::size_t(i)] > 1500.0 && !plan.hoods()[std::size_t(i)].suburb && i!=downtown && plan.hoods()[std::size_t(i)].town == plan.starterTown())
            others.push_back(i);
    for (std::size_t i = others.size(); i > 1; --i) std::swap(others[i - 1], others[r.below(std::uint32_t(i))]);
    std::array<int, kSeries> homes{};
    homes.fill(downtown);
    for (int s = 1; s < kSeries - 1; ++s) homes[std::size_t(s)] = others.empty() ? downtown : others[std::size_t(s - 1) % others.size()];
    return homes;                               
}

std::vector<Mission> generateMissions(const town::Plan& plan) {
    if (!plan.frame().home() || plan.towns().empty() || !town::province::hostsStarter(plan.frame(),plan.startCentre())) return {};
    const std::vector<Spot> spots = roadSpots(plan);
    if (spots.empty() || plan.hoods().empty()) return {};
    const std::array<int, kSeries> homes = seriesHomes(plan);
    std::vector<Mission> out;
    out.reserve(kMissions);
    std::vector<glm::dvec2> starts;
    for (int id = 0; id < kMissions; ++id) {
        Rng r(rng::hash(plan.island().seed(), 0x5EED5, id));
        Mission m;
        m.id = id;
        m.series = Series(id / kPerSeries);
        const int index = id % kPerSeries;
        const bool taxi = m.series == Series::Taxi;
        m.kind = taxi ? Kind::Fare : index % 2 == 0 ? Kind::Checkpoints : Kind::Delivery;
        const town::Neighbourhood& home = plan.hoods()[std::size_t(homes[std::size_t(m.series)])];
        const bool atHome = r.chance(0.8f);

                                                                                     
        const auto startOk = [&](const Spot& s, double spacing) {
            if (s.sw <= 0.0 || !s.clear || (atHome && far(s.p, home.centre) > home.reach * 1.2)) return false;
            return std::all_of(starts.begin(), starts.end(), [&](glm::dvec2 q) { return far(q, s.p) > spacing; });
        };
        std::optional<Spot> start = pick(r, spots, [&](const Spot& s) { return startOk(s, 80.0); });
        if (!start) start = pick(r, spots, [&](const Spot& s) { return startOk(s, 20.0); });
        if (!start) start = spots[r.below(std::uint32_t(spots.size()))];
        const double side = r.chance(0.5f) ? 1.0 : -1.0;
        m.start = start->sidewalk(side);
        m.facing = -start->left * side;
        starts.push_back(m.start);

        const auto within = [&](glm::dvec2 from, double lo, double hi) {
            std::optional<Spot> s = pick(r, spots, [&](const Spot& q) { return far(q.p, from) >= lo && far(q.p, from) <= hi; });
            if (!s) s = pick(r, spots, [&](const Spot& q) { return far(q.p, from) >= lo * 0.5; });
            return s ? *s : spots[r.below(std::uint32_t(spots.size()))];
        };
        const float ease = 1.0f - 0.02f * float(index);                                   
        if (m.kind == Kind::Checkpoints) {
            const int n = std::min(6, 3 + index / 4 + r.range(0, 1));
            glm::dvec2 at = m.start;
            double path = 0.0;
            for (int k = 0; k < n; ++k) {
                const glm::dvec2 q = within(at, 150.0, 500.0).p;
                path += far(q, at);
                m.points.push_back(at = q);
            }
            if (r.chance(0.6f)) m.time = float(20.0 + 1.5 * path / 12.0) * ease;
        } else {
            const Spot pickUp = taxi ? *start : within(m.start, 150.0, 600.0);
            const Spot drop = taxi ? within(pickUp.p, 800.0, 3000.0) : within(pickUp.p, 1500.0, 5000.0);
            m.points = {pickUp.kerbside(taxi ? side : 1.0), drop.kerbside(1.0)};
            const double dist = far(m.points[0], m.points[1]);
            if (taxi) m.time = float(30.0 + 1.6 * dist / 12.0) * ease;
            else {
                m.condition = index % 6 == 1 ? Condition::None : index % 6 == 3 ? Condition::KeepCar : Condition::Chaser;
                if (m.condition == Condition::None) m.time = float(30.0 + 1.5 * dist / 14.0) * ease;
            }
        }
        out.push_back(std::move(m));
    }
    return out;
}

void mapMissions(const std::vector<Mission>& ms, std::vector<std::uint8_t>& rgb, int size, double half) {
    const double texel = 2.0 * half / size;
    for (const Mission& m : ms) {
        const glm::ivec2 c((m.start + half) / texel);
        const glm::vec3 colour = seriesColour(m.series);
        for (int dy = -3; dy <= 3; ++dy)
            for (int dx = -3; dx <= 3; ++dx) {
                const glm::ivec2 q = c + glm::ivec2(dx, dy);
                if (q.x < 0 || q.y < 0 || q.x >= size || q.y >= size) continue;
                const bool rim = std::abs(dx) == 3 || std::abs(dy) == 3;
                for (int k = 0; k < 3; ++k)
                    rgb[(std::size_t(q.y) * std::size_t(size) + std::size_t(q.x)) * 3 + std::size_t(k)] =
                        rim ? 0 : std::uint8_t(colour[k] * 255.0f);
            }
    }
}

}                       
