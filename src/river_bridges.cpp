#include "roads.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace town {
namespace {

struct RiverSpan {
    double foot0, bank0, bank1, foot1;
    double floor0, floor1, rise, score;
};

std::vector<double> roadArcs(const Road& road) {
    std::vector<double> arcs(road.pts.size());
    for (std::size_t i = 1; i < arcs.size(); ++i)
        arcs[i] = arcs[i - 1] + glm::distance(road.pts[i], road.pts[i - 1]);
    return arcs;
}

glm::dvec2 pointAt(const Road& road, const std::vector<double>& arcs, double at) {
    if (at<=0.) return road.pts.front();
    if (at>=arcs.back()) return road.pts.back();
    const auto i = std::size_t(std::lower_bound(arcs.begin() + 1, arcs.end(), at) - arcs.begin());
    return glm::mix(road.pts[i - 1], road.pts[i], (at - arcs[i - 1]) / (arcs[i] - arcs[i - 1]));
}

std::optional<RiverSpan> findSpan(const RoadNet& net, std::size_t roadId, const std::vector<double>& arcs,
                                  const terrain::Island& land, bool fallback) {
    const auto& road = net.roads[roadId];
    const auto& water = land.watershed();
    std::optional<RiverSpan> best;
    for (std::size_t i = 1; i < road.pts.size(); ++i) {
        const auto start = road.pts[i - 1], end = road.pts[i];
        const double length = glm::distance(start, end);
        const double arc = arcs[i - 1];
        if (length < 1e-6) continue;
        const auto along = (end - start) / length;
        std::vector<std::size_t> streams;
        const int steps = int(std::ceil(length / terrain::Watershed::kMaxBankReach));
        for (int j = 0; j < steps; ++j) {
            const auto nearby = water.reachesNear(glm::mix(start, end, (double(j) + 0.5) / steps));
            streams.insert(streams.end(), nearby.begin(), nearby.end());
        }
        std::sort(streams.begin(), streams.end());
        streams.erase(std::unique(streams.begin(), streams.end()), streams.end());
        for (const auto reach : streams) {
            const auto& stream = water.reaches()[reach];
            if (stream.kind == terrain::Watercourse::Wetland) continue;
            const auto cross = segmentCross(start, end, stream.from.position, stream.to.position);
            if (!cross) continue;
            const auto flow = glm::normalize(stream.to.position - stream.from.position);
            const double normality = std::abs(along.x * flow.y - along.y * flow.x);
            if (normality < (fallback ? 0.18 : 0.76)) continue;
            const double half = glm::mix(stream.from.halfWidth, stream.to.halfWidth, cross->y);
            const double span = half / normality + 8.0;
            const double at = arc + cross->x * length;
            if (std::any_of(net.viaducts.begin(), net.viaducts.end(), [&](const auto& deck) {
                return deck.road == roadId && deck.clearUnder(at);
            })) continue;
            const auto bank = [&](double sign) {
                if (!fallback) return at + sign * span;
                for (double d = half; d <= 560.0; d += 2.0) {
                    const double s = at + sign * d;
                    if (s <= 5.0 || s >= arcs.back() - 5.0) break;
                    if (!land.reservesWater(pointAt(road, arcs, s), 5.0)) return s;
                }
                return at;
            };
            double bank0 = bank(-1.0), bank1 = bank(1.0);
            if (bank0 >= at || bank1 <= at) continue;
            double mergeHeight = 0.0;
            std::vector<const Viaduct*> merged;
            if (fallback) {
                for (const auto& other : net.viaducts) {
                    if (other.road != roadId || !other.river || other.s1 < bank0 - 45.0 || other.s0 > bank1 + 45.0) continue;
                    bank0 = std::min(bank0, other.a0);
                    bank1 = std::max(bank1, other.a1);
                    for (const auto s : {other.a0, other.a1})
                        mergeHeight = std::max(mergeHeight, other.top(s, 0.0));
                    merged.push_back(&other);
                }
            }
            double available = std::min(bank0, arcs.back() - bank1) - 5.0;
            for (const auto& other : net.viaducts) {
                if (other.road != roadId || std::find(merged.begin(), merged.end(), &other) != merged.end()) continue;
                const double space = std::max(bank0 - other.s1, other.s0 - bank1);
                available = std::min(available, space);
            }
            const double shipping = glm::smoothstep(24., 92., half);
            const double ramp = std::min(available, (fallback ? 145. : 66.) + 265.*shipping);
            if (ramp < 32.0 || ramp > available) continue;
            const double foot0 = bank0 - ramp, foot1 = bank1 + ramp;
            const auto p0 = pointAt(road, arcs, bank0), p1 = pointAt(road, arcs, bank1);
            if ((merged.empty() && glm::distance(p0, p1) < 0.85 * (bank1 - bank0)) ||
                land.reservesWater(p0, 3.0) || land.reservesWater(p1, 3.0)) continue;
            const double h0 = roadHeight(land, pointAt(road, arcs, foot0));
            const double h1 = roadHeight(land, pointAt(road, arcs, foot1));
            const double grade = std::abs(h1 - h0) / (foot1 - foot0);
            if (grade > 0.05) continue;
            const double water = glm::mix(stream.from.surface, stream.to.surface, cross->y);
            const double needed = std::max({water + 3.2 + (fallback ? 5. : 17.)*shipping + kDeckDepth, roadHeight(land, p0), roadHeight(land, p1), mergeHeight});
            const double rampFraction = ramp / (foot1 - foot0);
            const double rise = std::max(0.0, needed - glm::mix(std::min(h0, h1), std::max(h0, h1), rampFraction));
            if (1.25 * rise / ramp + grade > (fallback ? 0.17 : 0.13)) continue;
            const double score = bank1 - bank0 + 100.0 * grade + 10.0 * rise;
            if (!best || score < best->score)
                best = RiverSpan{foot0, bank0, bank1, foot1, h0, h1, rise, score};
        }
    }
    return best;
}

void install(RoadNet& net, std::size_t i, std::vector<double>& arcs, const RiverSpan& s) {
    auto& road = net.roads[i];
    for (const double at : {s.foot1, s.bank1, s.bank0, s.foot0}) {
        const auto i = std::size_t(std::lower_bound(arcs.begin(), arcs.end(), at) - arcs.begin());
        if (i==0 || i==arcs.size() || std::abs(arcs[i] - at) < 1e-5 || std::abs(arcs[i - 1] - at) < 1e-5) continue;
        const double t = (at - arcs[i - 1]) / (arcs[i] - arcs[i - 1]);
        const auto p = glm::mix(road.pts[i - 1], road.pts[i], t);
        road.pts.insert(road.pts.begin() + std::ptrdiff_t(i), p);
    }
    Viaduct bridge;
    bridge.road = i;
    bridge.river = true;
    bridge.s0 = s.foot0;
    bridge.s1 = s.foot1;
    bridge.a0 = s.bank0;
    bridge.a1 = s.bank1;
    bridge.h0 = s.floor0;
    bridge.h1 = s.floor1;
    bridge.ramp = s.bank0 - s.foot0;
    bridge.rise = s.rise;
    if (s.bank1-s.bank0 > 156. && bridge.ramp > 85.)
        bridge.pylons = {s.bank0+(s.bank1-s.bank0)*.14,s.bank1-(s.bank1-s.bank0)*.14};
    std::erase_if(net.viaducts, [&](const auto& other) {
        return other.road == i && other.river && other.a0 >= s.bank0 && other.a1 <= s.bank1;
    });
    net.viaducts.push_back(std::move(bridge));
    arcs = roadArcs(road);
}

struct WetRun {
    double start, end, surface;
};

// Reuse the watershed's spatial index. Only refine blocks near a bank, and
// sample both outer lanes as well as the road axis (bends can clip a river
// without the two centrelines ever crossing).
std::vector<WetRun> wetRuns(const Road& road, const std::vector<double>& arcs, const terrain::Watershed& water) {
    std::vector<WetRun> runs;
    const double half = road.width*.5;
    for (std::size_t i=1;i<arcs.size();++i) {
        const double length = arcs[i]-arcs[i-1];
        if (length<1e-6) continue;
        const auto axis = (road.pts[i]-road.pts[i-1])/length;
        const auto side = glm::dvec2(-axis.y,axis.x)*half;
        for (double offset=0.;offset<length;offset+=128.) {
            const double n = std::min(length-offset,128.);
            const auto p = road.pts[i-1]+axis*offset;
            const auto mid = water.sample(p+axis*(n*.5));
            if (!mid || mid->signedBankDistance>n*.5+half+8.) continue;
            const int count = int(std::ceil(n/4.));
            for (int k=0;k<=count;++k) {
                const double t = n*k/count;
                const double arc = arcs[i-1]+offset+t;
                for (double lane : {-1.,0.,1.}) {
                    const auto wet = water.sample(p+axis*t+side*lane);
                    if (!wet || wet->signedBankDistance>=0.) continue;
                    if (runs.empty() || arc-runs.back().end>36.) runs.push_back({arc,arc,wet->surface});
                    auto& run = runs.back();
                    run.end = arc;
                    run.surface = std::max(run.surface,wet->surface);
                }
            }
        }
    }
    return runs;
}

std::optional<RiverSpan> safeguard(const RoadNet& net, std::size_t id, const std::vector<double>& arcs,
                                   const terrain::Island& land, const WetRun& run) {
    const auto& road = net.roads[id];
    const double length = arcs.back();
    const double target = run.surface + kDeckDepth + 3.2;
    const auto h = [&](double s) { return roadHeight(land,pointAt(road,arcs,s)); };
    double bank0 = run.start - std::min(8.,run.start*.25);
    double bank1 = run.end + std::min(8.,(length-run.end)*.25);
    double retained = 0.;
    for (const auto& v : net.viaducts) {
        if (v.road!=id || v.s1<bank0 || v.s0>bank1) continue;
        if (!v.river) return {};
        if (v.over(run.start) && v.over(run.end) &&
            std::min(v.top(run.start,0.),v.top(run.end,0.)) >= run.surface+kDeckDepth+.45) return {};
        // A meander can enter the approach of an already planned crossing.
        // Keep its clearance when the two spans have to become one.
        bank0 = std::min(bank0,v.a0);
        bank1 = std::max(bank1,v.a1);
        retained = std::max({retained,v.top(v.a0,0.),v.top(v.a1,0.)});
    }
    double room = std::min(bank0,length-bank1);
    for (const auto& v : net.viaducts) {
        if (v.road!=id || (v.river && v.a0>=bank0 && v.a1<=bank1)) continue;
        room = std::min(room,std::max(bank0-v.s1,v.s0-bank1));
    }
    // A road terminating in water has no far abutment.
    if (room<2.) return {};
    const double ramp = std::min(145.,room);
    const double foot0 = bank0-ramp, foot1 = std::min(length,bank1+ramp);
    const double h0 = h(foot0), h1 = h(foot1);
    const double base = glm::mix(std::min(h0,h1),std::max(h0,h1),ramp/(foot1-foot0));
    // Short approaches trade headroom for a traversable grade, keeping the
    // surface dry even where there is no space for a full shipping channel.
    const double rise = std::max({0.,retained-base,run.surface+.75-base,std::min(target-base,.092*ramp)});
    return RiverSpan{foot0,bank0,bank1,foot1,h0,h1,rise,0.};
}

} // namespace

void addRiverBridges(RoadNet& net, const terrain::Island& land) {
    if (land.watershed().reaches().empty()) return;
    for (std::size_t i = 0; i < net.roads.size(); ++i) {
        auto& road = net.roads[i];
        if (road.pts.size() < 2 || road.hood >= 0 || road.kind == RoadKind::Ring || road.sidewalk > 0.0)
            continue;
        auto arcs = roadArcs(road);
        while (true) {
            auto span = findSpan(net, i, arcs, land, false);
            if (!span) span = findSpan(net, i, arcs, land, true);
            if (!span) break;
            install(net,i,arcs,*span);
        }
        // The preferred crossings above are straight and maintain shipping
        // clearance. Check the actual wetted road width too. A shallow angle,
        // tight bend or nearby bank must not leave the asphalt on the bed.
        for (const auto& run : wetRuns(road,arcs,land.watershed()))
            if (const auto span = safeguard(net,i,arcs,land,run)) install(net,i,arcs,*span);
    }

    gradeRoads(net, land, true);
}

} // namespace town
