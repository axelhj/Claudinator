#include "tracks.hpp"
#include "district_junctions.hpp"
#include "planning_batch.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <unordered_set>

namespace town {
namespace {

constexpr double kCorner = 15.0;

                                                                                            
                                                                                  
std::vector<glm::dvec2> nearestRoads(const RoadNet& net, glm::dvec2 p) {
    std::vector<glm::dvec2> out, main;
                                                                                          
                                                                                      
    std::vector<std::pair<double, std::size_t>> order;
    for (std::size_t i = 0; i < net.roads.size(); ++i) {
        const RoadNet::Box b = i < net.bounds.size() ? net.bounds[i] : RoadNet::Box{glm::dvec2(-1e18), glm::dvec2(1e18)};
        const double bound = glm::length(glm::max(glm::max(b.lo - p, p - b.hi), 0.0));
        if (!net.roads[i].slip && bound <= 3.0 * kFarmReach) order.push_back({bound, i});
    }
    std::sort(order.begin(), order.end());
    std::vector<double> found;                                                                
    for (const auto& [bound, i] : order) {
        if (found.size() >= 12 && bound > found.front()) break;
        const Road& r = net.roads[i];
        double best = std::numeric_limits<double>::max();
        glm::dvec2 at{0.0};
        for (std::size_t k = 1; k < r.pts.size(); ++k) {
            const glm::dvec2 x = closestOnSegment(p, r.pts[k - 1], r.pts[k]);
            if (glm::length(x - p) < best) best = glm::length(x - p), at = x;
        }
        if (r.pts.size()<2 || !atGrade(net,i,at)) continue;
        (r.hood < 0 ? main : out).push_back(at);
        if (r.hood >= 0) {
            found.push_back(best), std::push_heap(found.begin(), found.end());
            if (found.size() > 12) std::pop_heap(found.begin(), found.end()), found.pop_back();
        }
    }
    const auto nearer = [&](glm::dvec2 a, glm::dvec2 b) { return glm::length(a - p) < glm::length(b - p); };
    std::sort(out.begin(), out.end(), nearer);
    if (out.size() > 12) out.resize(12);
    for (const glm::dvec2 m : main)
        if (glm::length(m - p) < 3.0 * kFarmReach) out.push_back(m);
    std::sort(out.begin(), out.end(), nearer);
    return out;
}

                                                                                           
                                                  
std::vector<glm::dvec2> route(const Farm& f, glm::dvec2 t, bool direct) {
    const glm::dvec2 l = f.local(t);
    const double eb0 = l.y > 0.5 ? 1.0 : 0.0, ea = std::round(l.x), eb = std::round(l.y);
    std::vector<glm::dvec2> local{{0.5, 0.5}, {0.5, eb0}, {ea, eb0}, {ea, eb}, {l.x, eb}, l};
    if (direct) local = {{0.5, 0.5}, {0.5, eb0}, l};
    std::vector<glm::dvec2> out;
    for (std::size_t i = 0; i < local.size(); ++i) {
        const glm::dvec2 w = f.pos(local[i].x, local[i].y);
        if (out.empty() || glm::length(w - out.back()) > 1.0) out.push_back(w);
        else if (i + 1 == local.size() && out.size() > 1) out.back() = w;                                
    }
    return out;
}

                                                                                
bool endAtRoad(const RoadNet& net, std::vector<glm::dvec2>& pts) {
    double walked = 0.0;
    for (std::size_t i = 1; i < pts.size(); ++i) {
        const glm::dvec2 p = pts[i - 1], q = pts[i];
        double bestT = 2.0;
        std::size_t owner=0;
        const glm::dvec2 lo = glm::min(p, q), hi = glm::max(p, q);
        for (std::size_t ri = 0; ri < net.roads.size(); ++ri) {
            const Road& r = net.roads[ri];
            if (ri < net.bounds.size() && (glm::any(glm::lessThan(net.bounds[ri].hi, lo)) || glm::any(glm::greaterThan(net.bounds[ri].lo, hi))))
                continue;                               
            for (std::size_t k = 1; k < r.pts.size(); ++k)
                if (const auto x = segmentCross(p, q, r.pts[k - 1], r.pts[k]); x && x->x < bestT &&
                                                                                walked + x->x * glm::length(q - p) > 10.0)
                    bestT = x->x, owner=ri;
        }
        walked += glm::length(q - p);
        if (bestT <= 1.0) {
            pts[i] = p + (q - p) * bestT;
            pts.resize(i + 1);
            return !net.roads[owner].slip && atGrade(net,owner,pts.back());
        }
    }
    return true;
}

                                                                                         
                            
// A route aimed at a public street may have been shortened by endAtRoad,
// or its rounded corner may now graze a slip lane. Try the next street.
bool clearOfRamps(const RoadNet& net, const Track& track) {
    for (auto i=net.roads.size(); i && net.roads[i-1].slip; --i) {
        const auto& road=net.roads[i-1];
        const double gap=road.halfCorridor()+kTrackHalf+2.;
        if (i<=net.bounds.size() && (glm::any(glm::lessThan(net.bounds[i-1].hi,track.lo-gap)) ||
                                    glm::any(glm::lessThan(track.hi+gap,net.bounds[i-1].lo)))) continue;
        for (std::size_t k=1;k<track.pts.size();++k) for (std::size_t j=1;j<road.pts.size();++j) {
            const auto a=track.pts[k-1], b=track.pts[k], p=road.pts[j-1], q=road.pts[j];
            if (segmentCross(a,b,p,q) || segmentDistance(a,p,q)<gap || segmentDistance(b,p,q)<gap ||
                segmentDistance(p,a,b)<gap || segmentDistance(q,a,b)<gap) return false;
        }
    }
    return true;
}

bool fits(const HoodCoverage& coverage, const terrain::Island& island, const std::vector<Neighbourhood>& hoods, const std::vector<glm::dvec2>& pts) {
    double total = 0.0;
    for (std::size_t i = 1; i < pts.size(); ++i) total += glm::length(pts[i] - pts[i - 1]);
    double walked = 0.0;
    for (std::size_t i = 1; i < pts.size(); ++i) {
        const double len = glm::length(pts[i] - pts[i - 1]);
        int k = 0;
        for (double s = 0.0; s < len; s += 8.0, ++k) {
            const glm::dvec2 p = pts[i - 1] + (pts[i] - pts[i - 1]) * (s / len);
            if (k % 2 == 0 && island.ground(p) < 1.0) return false;
            if (!coverage.near(p)) continue;
            const Region r = hoodAt(island, hoods, p);
            if (r.hood >= 0 && !r.green && total - (walked + s) > 30.0) return false;
        }
        walked += len;
    }
    return true;
}

                                                                            
std::vector<glm::dvec2> rounded(const std::vector<glm::dvec2>& pts) {
    std::vector<glm::dvec2> out{pts.front()};
    for (std::size_t i = 1; i + 1 < pts.size(); ++i) {
        const glm::dvec2 a = pts[i] - pts[i - 1], b = pts[i + 1] - pts[i];
        const double la = glm::length(a), lb = glm::length(b);
        const double turn = std::acos(std::clamp(glm::dot(a / la, b / lb), -1.0, 1.0));
        const double cut = std::min({kCorner * std::tan(turn * 0.5), la * 0.45, lb * 0.45});
        if (turn < 0.05 || cut < 0.5) {
            out.push_back(pts[i]);
            continue;
        }
        const glm::dvec2 p0 = pts[i] - a / la * cut, p1 = pts[i] + b / lb * cut;
        const int steps=std::max(4,int(std::ceil(turn/.23)));
        for (int k = 0; k <= steps; ++k) {
            const double t = double(k) / steps;
            out.push_back((1 - t) * (1 - t) * p0 + 2 * t * (1 - t) * pts[i] + t * t * p1);
        }
    }
    out.push_back(pts.back());
    return out;
}

}              

bool hasFarmstead(const terrain::Island& island, const std::vector<Neighbourhood>& hoods,
                  const RoadNet& roads, const Farm& f) {
    bool near = false;                            
    for (const RoadNet::Box& b : roads.towns)
        near = near || (!b.empty() && glm::all(glm::greaterThanEqual(f.site, b.lo - kFarmReach)) &&
                        glm::all(glm::lessThanEqual(f.site, b.hi + kFarmReach)));
    if (!near) return false;
    const Region r = regionAt(island, hoods, f.site);
    if (r.hood >= 0 || r.green || distanceToMainRoad(roads, f.site) < 40.0) return false;
    for (std::size_t i = 0; i < roads.roads.size(); ++i) {
        if (!roads.near(i, f.site, kFarmReach)) continue;
        const Road& road = roads.roads[i];
        for (std::size_t k = 1; k < road.pts.size(); ++k)
            if (segmentDistance(f.site, road.pts[k - 1], road.pts[k]) < kFarmReach) return true;
    }
    return false;
}

std::vector<Track> buildTracks(const terrain::Island& island, const std::vector<Neighbourhood>& hoods,
                               const RoadNet& roads) {
    std::vector<Track> out;


    std::unordered_set<std::uint64_t> candidates;
    for (const Road& road : roads.roads)
        for (std::size_t k = 1; k < road.pts.size(); ++k) {
            const auto a = road.pts[k - 1], b = road.pts[k];
            const glm::ivec2 lo(glm::floor((glm::min(a, b) - kFarmReach) / kFarmPitch));
            const glm::ivec2 hi(glm::floor((glm::max(a, b) + kFarmReach) / kFarmPitch));
            for (int j = lo.y; j <= hi.y; ++j)
                for (int i = lo.x; i <= hi.x; ++i) candidates.insert(grid::pack(i, j));
        }
    std::vector<glm::ivec2> sites;
    for (const RoadNet::Box& box : roads.towns) {
        if (box.empty()) continue;
        const glm::ivec2 lo(glm::floor((box.lo - kFarmReach) / kFarmPitch) - 1.0), hi(glm::ceil((box.hi + kFarmReach) / kFarmPitch) + 1.0);
        for (int j = lo.y; j <= hi.y; ++j)
            for (int i = lo.x; i <= hi.x; ++i) {
                if (!candidates.erase(grid::pack(i, j))) continue;
                sites.emplace_back(i,j);
            }
    }
    HoodCoverage coverage;
    coverage.include(hoods);
    out.resize(sites.size());
    planBatch(sites.size(), [&](std::size_t index) {
        const int i = sites[index].x, j = sites[index].y;
        const auto site = farm(island.seed(), i, j);
        if (island.shore(site.site) < 0.0 || !hasFarmstead(island, hoods, roads, site)) return;
        const Farm f = farm(island, i, j);
        const std::vector<glm::dvec2> targets = nearestRoads(roads, f.site);
        bool done = false;
        for (const bool direct : {false, true})
            for (std::size_t k = 0; k < targets.size() && !done; ++k) {
                std::vector<glm::dvec2> pts = route(f, targets[k], direct);
                if (!endAtRoad(roads,pts)) continue;
                if (pts.size() < 2 || !fits(coverage, island, hoods, pts)) continue;
                Track tr{i, j, rounded(pts)};
                tr.lo = tr.hi = tr.pts[0];
                for (const glm::dvec2 p : tr.pts) tr.lo = glm::min(tr.lo, p), tr.hi = glm::max(tr.hi, p);
                if (!clearOfRamps(roads,tr)) continue;
                out[index] = std::move(tr);
                done = true;
            }
    });
    std::erase_if(out, [](const Track& track) { return track.pts.empty(); });
    return out;
}

double trackDistance(const std::vector<Track>& tracks, glm::dvec2 p, double within) {
    double d = std::numeric_limits<double>::max();
    for (const Track& t : tracks) {
        if (p.x < t.lo.x - within || p.x > t.hi.x + within || p.y < t.lo.y - within || p.y > t.hi.y + within)
            continue;
        for (std::size_t k = 1; k < t.pts.size(); ++k) d = std::min(d, segmentDistance(p, t.pts[k - 1], t.pts[k]));
    }
    return d;
}

}                   
