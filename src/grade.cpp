#include "mountain_grade.hpp"
#include "motorway.hpp"
#include "province_grade.hpp"

#include "grid.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <mutex>
#include <unordered_map>

namespace town {
namespace {

constexpr double kPinReach = 40.0;
constexpr double kPinGrade = 0.08;
constexpr double kSmooth = 12.0;
constexpr double kMaxGrade = 0.12;
constexpr double kMaxJunctionAllowance = 0.25;

std::vector<double> arcsOf(const Road& r) {
    std::vector<double> at(r.pts.size(), 0.0);
    for (std::size_t i = 1; i < r.pts.size(); ++i) at[i] = at[i - 1] + glm::length(r.pts[i] - r.pts[i - 1]);
    return at;
}

std::vector<double> window(const std::vector<double>& v, int w, bool max) {
    std::vector<double> out(v.size());
    for (std::size_t i = 0; i < v.size(); ++i) {
        const std::size_t a = i >= std::size_t(w) ? i - std::size_t(w) : 0, b = std::min(v.size() - 1, i + std::size_t(w));
        double acc = max ? -1e18 : 0.0;
        for (std::size_t k = a; k <= b; ++k) acc = max ? std::max(acc, v[k]) : acc + v[k];
        out[i] = max ? acc : acc / double(b - a + 1);
    }
    return out;
}

}

double RoadProfile::baseHeight(double s) const {
    if (grade.empty()) return 0.0;
    const double x = std::clamp(s / kGradeStep, 0.0, double(grade.size() - 1));
    const std::size_t i = std::min(std::size_t(x), grade.size() - 1), j = std::min(i + 1, grade.size() - 1);
    return grade[i] + (grade[j] - grade[i]) * (x - double(i));
}

struct GradePin {
    std::size_t vertex;
    bool preserveClearance;
};

using PassArcs=std::unordered_map<std::uint64_t,glm::dvec2>;

struct LazyGrade {
    std::shared_ptr<const terrain::Island> terrain;
    std::vector<GradePin> junctions;
    std::vector<Viaduct> spans;
    std::once_flag ready;
    RoadProfile data;
    std::optional<glm::dvec2> joins;
    std::unique_ptr<PassArcs> pass;
};

static void indexSpans(const Road& road) {
    // One winding route can span several valleys. Keep a conservative
    // arc interval in each cell so only the local spans are considered.
    road.grade->pass=std::make_unique<PassArcs>();
    double arc=0.;
    for (std::size_t k=1;k<road.pts.size();++k) {
        const auto a=road.pts[k-1],b=road.pts[k];
        const double next=arc+glm::distance(a,b);
        const auto lo=glm::min(a,b)-.1,hi=glm::max(a,b)+.1;
        const auto from=grid::cellAt(lo.x,lo.y),to=grid::cellAt(hi.x,hi.y);
        for (int z=from.z;z<=to.z;++z) for (int x=from.x;x<=to.x;++x) {
            auto [it,added]=road.grade->pass->try_emplace(grid::key({x,z}),arc,next);
            if (!added) it->second.y=next;
        }
        arc=next;
    }
}

void province::surveyLevels(RoadNet& net) {
    stableLayers(net);
    for (std::size_t i=0;i<net.roads.size();++i) {
        const auto& road=net.roads[i];
        if (!road.continental || road.sidewalk>0. || !road.grade || road.pts.size()<2) continue;
        auto& grade=*road.grade;
        // Bridge spans keep their detailed, clearance-constrained solver.
        if (!grade.spans.empty() || !grade.terrain) continue;
        std::call_once(grade.ready,[&] {
            const auto start=net.viaducts.size();
            grade.data=profile(net,i,*grade.terrain,grade.junctions);
            if (net.viaducts.size()>start) indexSpans(road);
        });
    }
}

bool mountainRoad(const Road& road) { return road.grade && road.grade->joins; }

// Extreme routes are solved together with their cuts and viaducts.
// Publish the exact profile the survey tested, without resampling the
// terrain after adjacent paths have been cut into the same mountainside.
void surveyedPass(Road& road,glm::dvec2 ends,RoadProfile profile) {
    road.grade=std::make_shared<LazyGrade>();
    road.grade->joins=ends;
    indexSpans(road);
    std::call_once(road.grade->ready,[&]{ road.grade->data=std::move(profile); });
}

bool engineeredPass(const Road& road) { return mountainRoad(road) && road.grade->pass; }

bool spanInCell(const Road& road,const Viaduct& span,grid::CellCoord cell) {
    if (!road.grade || !road.grade->pass) return true;
    const auto& index=*road.grade->pass;
    const auto it=index.find(grid::key(cell));
    return it!=index.end() && it->second.y>=span.s0 && it->second.x<=span.s1;
}

void gradeMountainRoads(RoadNet& net, const terrain::Island& land, const std::vector<glm::dvec2>& joins) {
    if (net.roads.empty()) return;
    gradeRoads(net,land);
    for (std::size_t i=0;i<net.roads.size();++i) net.roads[i].grade->joins = joins[i];
}

double Road::gradeAt(double s) const {
    if (!grade) return 0.0;
    const auto& data = profile();
    const double base = data.baseHeight(s);
    double h = base;
    const auto& pins = data.pins;

    const auto b = std::upper_bound(pins.begin(), pins.end(), s, [](double v, glm::dvec2 p) { return v < p.x; });
    const auto pull = [&](glm::dvec2 pin, double gap) {
        const double reach = std::min(std::max(kPinReach, 1.5 * std::abs(pin.y) / kPinGrade), gap * 0.5);
        const double t = std::clamp(std::abs(s - pin.x) / std::max(reach, 1e-6), 0.0, 1.0);
        return pin.y * (1.0 - t * t * (3.0 - 2.0 * t));
    };
    const double gap = (b != pins.end() && b != pins.begin()) ? b->x - (b - 1)->x : 1e18;

    if (gap > 1e-6 && gap < 500. && !std::any_of(grade->spans.begin(), grade->spans.end(),
            [&](const Viaduct& v) { return v.s0 < b->x && v.s1 > (b-1)->x; })) {
        const auto a = *(b - 1);
        const auto z = *b;
        const double budget = gap * kPinGrade / 3.;
        if (std::max(std::abs(a.y),std::abs(z.y)) > budget)
            return glm::mix(data.baseHeight(a.x)+a.y, data.baseHeight(z.x)+z.y, (s-a.x)/gap);
    }
    if (b != pins.begin()) h += pull(*(b - 1), gap);
    if (b != pins.end()) h += pull(*b, gap);
    // Respect the surveyed deck over water. The unpinned profile can
    // still follow a high ridge hundreds of metres above a river. Lifting
    // the pinned approach back to that ridge over one ramp made a cliff.
    if (h < base)
        for (const auto& deck : grade->spans)
            if (deck.river && deck.over(s))
                return glm::mix(h,std::clamp(deck.top(s,h),h,base),deck.ease(s));
    return h;
}

static RoadProfile buildProfile(const Road& r, const terrain::Island& island, const std::vector<GradePin>& junctions) {
    const std::vector<double> at = arcsOf(r);
    const int n = int(std::ceil(at.back() / kGradeStep)) + 1;

    std::vector<double> raw(static_cast<std::size_t>(n), 0.0);
    std::size_t seg = 1;
    const double hw = r.halfCorridor() + 0.5;
    const int across = std::max(2, int(std::ceil(2.0 * hw / 2.0)));
    for (int i = 0; i < n; ++i) {
        const double s = std::min(i * kGradeStep, at.back());
        while (seg + 1 < r.pts.size() && at[seg] < s) ++seg;
        const glm::dvec2 a = r.pts[seg - 1], b = r.pts[seg];
        const double len = std::max(at[seg] - at[seg - 1], 1e-9);
        const glm::dvec2 d = (b - a) / len, side(-d.y, d.x), p = a + d * (s - at[seg - 1]);
        // The uphill edge goes into the slope and the downhill edge rests
        // on a fill bank. Following the highest verge would perch both high.
        if (mountainRoad(r)) {
            raw[std::size_t(i)] = island.ground(p) + .16;
            continue;
        }
        double h = -1e18;
        for (int k = 0; k <= across; ++k) h = std::max(h, island.ground(p + side * (-hw + 2.0 * hw * k / across)));
        raw[std::size_t(i)] = h + 0.12;
    }
    const int w = int(std::round(kSmooth / kGradeStep));
    std::vector<double> g = window(window(raw, w, !mountainRoad(r)), w, false);
    if (r.grade->joins) {
        // Keep both ends on the parent road. The admissible heights at
        // each station are bounded by the previous point and the distance
        // left to descend or climb to the far junction.
        const auto ends = *r.grade->joins;
        constexpr double slope = .11;
        g.front() = ends.x;
        for (int i=1;i<n;++i) {
            const double remaining = std::max(0.,at.back()-i*kGradeStep);
            const double target = std::clamp(g[i],ends.y-slope*remaining,ends.y+slope*remaining);
            const double run = std::min(kGradeStep,at.back()-(i-1)*kGradeStep);
            g[i] = g[i-1]+kGradeStep*std::clamp((target-g[i-1])/run,-slope,slope);
        }
        RoadProfile profile;
        profile.grade.assign(g.begin(),g.end());
        return profile;
    }
    for (const auto& bridge : r.grade->spans) {
        for (int i = int(bridge.s0 / kGradeStep); i < n && i * kGradeStep <= bridge.s1; ++i) {
            double& y = g[std::size_t(i)];
            y = std::max(y, bridge.top(i * kGradeStep, y));
        }
    }
    std::vector<double> drop(g.size(), kMaxGrade * kGradeStep);
    if (r.kind == RoadKind::Highway) limitMotorwayGrade(r, at, kMaxGrade * kGradeStep, drop);
    for (std::size_t i = 1; i < g.size(); ++i) g[i] = std::max(g[i], g[i - 1] - drop[i - 1]);
    for (std::size_t i = g.size() - 1; i-- > 0;) g[i] = std::max(g[i], g[i + 1] - drop[i]);
    RoadProfile profile;
    profile.grade.assign(g.begin(), g.end());
    for (const auto& pin : junctions) {
        const double s = at[pin.vertex];
        const double pull = roadHeight(island, r.pts[pin.vertex]) - profile.baseHeight(s);

        const double allowance = std::clamp(-0.35 * pull, 0.0, kMaxJunctionAllowance);
        profile.pins.push_back({s, pin.preserveClearance ? std::max(allowance, pull) : pull});
    }
    return profile;
}

const RoadProfile& Road::profile() const {
    static const RoadProfile flat;
    if (!grade) return flat;
    std::call_once(grade->ready, [&] { grade->data = buildProfile(*this, *grade->terrain, grade->junctions); });
    return grade->data;
}

namespace {

#include "road_earthworks.hpp"

void CutRun::build(const terrain::Island& land) {
    const auto& road = *source;
    double arc = startArc;
    // The survey allows tall excavations in exposed bedrock. A steeper
    // cut keeps those faces inside the indexed 64 m earthwork strip.
    const bool surveyed=engineeredPass(road);
    cuts.batter = surveyed ? .62 : mountainRoad(road) ? 1. : 1.65;

    const float width = float(road.halfCorridor() + (mountainRoad(road) ? 8. : 16.));
    const auto append = [&](glm::dvec2 point, double height) {
        cuts.pts.push_back(point);
        cuts.floor.push_back(float(height - 0.24));
        cuts.widths.push_back(width);
    };
    bool connected = false;
    for (std::size_t i = first; i < endIndex; ++i) {
        const auto start = road.pts[i - 1], end = road.pts[i];
        const double length = glm::distance(start, end);
        if (length <= 1e-6) continue;
        const auto axis = (end - start) / length;
        const auto side = glm::dvec2(-axis.y, axis.x);
        const auto needsCut = [&](double t, double next) {
            const double middle = (t + next) * .5;
            const auto p = start + axis * middle;
            const double shoulder = road.halfCorridor() + 5.0;
            const double base = land.groundBeforeRoadCuts(p);
            const double high = std::max({base, land.groundBeforeRoadCuts(p + side * shoulder),
                                                land.groundBeforeRoadCuts(p - side * shoulder)});
            return road.grade ? high > road.gradeAt(arc + middle) - .45 : high - base > 1.65;
        };
        for (double t = 0.0; t < length - 1e-6; t += 8.0) {
            const double next = std::min(length, t + 8.0);
            const bool bridge = std::any_of(decks.begin(), decks.end(), [&](const auto& deck) {
                return arc + t < deck.y && arc + next > deck.x;
            });
            // A narrow rock tooth can lie between the centre and the
            // shoulder probes. Keep a continuous clearance plane over
            // ridge routes, even between the bearings of a viaduct. It
            // only removes ground above the pavement clearance.
            const bool cut = surveyed || (!bridge && needsCut(t, next));
            if (cut) {
                const auto grade = [&](double s) {
                    if (road.grade) return road.gradeAt(arc + s);
                    const auto p = start + axis * s;
                    return std::min({roadHeight(land, p), roadHeight(land, p + side * road.width * .5),
                                                        roadHeight(land, p - side * road.width * .5)});
                };
                if (surveyed && !bridge) {
                    if (!shelf) shelf=std::make_unique<PassShelf>();
                    shelf->add(start+axis*t,start+axis*next,grade(t),grade(next));
                }
                if (!connected) append(start + axis * t, grade(t));
                append(next == length ? end : start + axis * next, grade(next));
            } else if (connected) {
                cuts.floor.push_back(std::numeric_limits<float>::quiet_NaN());
                cuts.pts.push_back(start + axis * t);
                cuts.widths.push_back(width);
            }
            connected = cut;
        }
        arc += length;
    }
    if (connected) {
        cuts.floor.push_back(std::numeric_limits<float>::quiet_NaN());
        cuts.pts.push_back(road.pts[endIndex - 1]);
        cuts.widths.push_back(width);
    }
    cuts.buildIndex();
}

}

terrain::Cut roadCuts(const RoadNet& net, const terrain::Island& land) {


    auto data = std::make_shared<RoadEarthworks>(RoadEarthworks{land, {}});
    constexpr double reach = terrain::Cut::kReach;
    for (std::size_t i = 0; i < net.roads.size(); ++i) {
        const auto& road = net.roads[i];
        if (!road.grade && (road.hood >= 0 || !road.continental || road.dirt ||
            (road.kind != RoadKind::Arterial && road.kind != RoadKind::Highway))) continue;
        auto source = std::make_shared<const Road>(road);
        std::vector<glm::dvec2> decks;
        for (const auto& span : net.viaducts)
            if (span.road == i) decks.emplace_back(span.s0, span.s1);

        double arc = 0.;
        for (std::size_t k = 1; k < road.pts.size();) {
            auto run = std::make_shared<CutRun>();
            run->first = k;
            run->startArc = arc;
            run->source = source;
            run->decks = decks;
            do {
                const auto a = road.pts[k-1], b = road.pts[k];
                const auto lo = glm::min(a,b) - reach, hi = glm::max(a,b) + reach;
                const auto first = grid::cellAt(lo.x,lo.y), last = grid::cellAt(hi.x,hi.y);
                for (int z=first.z; z<=last.z; ++z) for (int x=first.x; x<=last.x; ++x) {
                    auto& runs = data->byCell[grid::key({x,z})];
                    if (runs.empty() || runs.back()!=run) runs.push_back(run);
                }
                arc += glm::distance(a,b);
                ++k;
            } while (k<road.pts.size() && arc-run->startArc < 768.);
            run->endIndex = k;
        }
    }
    terrain::Cut cuts;
    cuts.deferred = [data](glm::dvec2 p, double h) { return data->apply(p,h); };
    return cuts;
}

void gradeRoads(RoadNet& net, const terrain::Island& island, bool onlyExisting) {
    const auto key = [](glm::dvec2 p) { return grid::pack(std::int32_t(std::llround(p.x * 10.0)), std::int32_t(std::llround(p.y * 10.0))); };
    struct Junction {
        int count = 0;
        double narrowestGraded = std::numeric_limits<double>::infinity();
    };
    std::unordered_map<std::uint64_t, Junction> roadsAt;
    std::vector<bool> graded(net.roads.size(), true);
    for (const Viaduct& v : net.viaducts) if (!v.localSpan()) graded[v.road] = false;
    for (std::size_t ri = 0; ri < net.roads.size(); ++ri) {
        const Road& r = net.roads[ri];
        graded[ri] = graded[ri] && r.hood < 0 && r.kind != RoadKind::Ring && r.pts.size() >= 2 &&
                     (!onlyExisting || r.grade || r.intercity || r.slip);
        std::vector<std::uint64_t> mine;
        for (const glm::dvec2 p : r.pts) mine.push_back(key(p));
        std::sort(mine.begin(), mine.end());
        mine.erase(std::unique(mine.begin(), mine.end()), mine.end());
        for (const std::uint64_t k : mine) {
            Junction& at = roadsAt[k];
            ++at.count;
            if (graded[ri] && r.sidewalk <= 0.0) at.narrowestGraded = std::min(at.narrowestGraded, r.width);
        }
    }
    const auto snapshot = std::make_shared<const terrain::Island>(island);
    for (std::size_t ri = 0; ri < net.roads.size(); ++ri) {
        Road& r = net.roads[ri];
        if (!graded[ri]) continue;
        r.grade = std::make_shared<LazyGrade>();
        r.grade->terrain = snapshot;
        for (const auto& v : net.viaducts)
            if (v.road == ri && v.localSpan()) r.grade->spans.push_back(v);
        double arc = 0.0;
        for (std::size_t k = 0; k < r.pts.size(); ++k) {
            if (k) arc += glm::distance(r.pts[k], r.pts[k - 1]);
            const auto& spans = r.grade->spans;
            const bool endpoint = k == 0 || k + 1 == r.pts.size();
            // A short approach may use the last millimetre of road. Inserting
            // bridge vertices can round the recomputed length just below s1.
            // Always keep both endpoint pins, even at that rounding boundary.
            if (!endpoint && std::any_of(spans.begin(), spans.end(), [&](const Viaduct& v) {
                    return v.over(arc);
                })) continue;
            const auto& at = roadsAt.at(key(r.pts[k]));

            if (endpoint || at.count >= 2) r.grade->junctions.push_back({k, !endpoint && at.narrowestGraded < r.width});
        }
    }
}

}
