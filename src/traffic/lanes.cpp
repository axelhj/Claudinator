#include "junction.hpp"
#include "motorway.hpp"
#include "esplanade.hpp"
#include "district_junctions.hpp"
#include "traffic/lanes.hpp"
#include "traffic/lane_sampling.hpp"

#include "grid.hpp"

#include <algorithm>
#include <cmath>

namespace traffic {

namespace {

glm::dvec2 rightOf(glm::dvec2 d) { return {-d.y, d.x}; }                                      

float speedOf(town::RoadKind k) {
    switch (k) {
        case town::RoadKind::Highway: return 24.0f;
        case town::RoadKind::Ring: return 17.0f;
        case town::RoadKind::Arterial: return 14.0f;
        case town::RoadKind::Collector: return 11.0f;
        default: return 9.0f;
    }
}

}              

bool Lanes::acrossMedian(glm::dvec2 from,glm::dvec2 to) const {
    return std::any_of(medians.begin(),medians.end(),[&](const auto& strip) {
        return strip.overlaps(from,to,1.05);
    });
}

std::optional<double> Lanes::height(int lane, glm::dvec2 p) const {
    if (!plan) return std::nullopt;
    if (const float h=lanes[std::size_t(lane)].deckHeight; h>0.f) return h;
    return town::surfaceHeight(plan->island(), plan->roads(), lanes[std::size_t(lane)].road, p);
}

void measure(Lane& l) {
    l.at.assign(l.pts.size(), 0.0);
    for (std::size_t i = 1; i < l.pts.size(); ++i) l.at[i] = l.at[i - 1] + glm::length(l.pts[i] - l.pts[i - 1]);
}

std::vector<glm::dvec2> offsetLine(const std::vector<glm::dvec2>& line, double d) {
                                                                                     
    std::vector<glm::dvec2> p;
    for (const glm::dvec2& q : line)
        if (p.empty() || glm::distance(p.back(), q) > 1e-4) p.push_back(q);
    if (p.size() < 2) return p;
    std::vector<glm::dvec2> out;
    for (std::size_t i = 0; i < p.size(); ++i) {
        const glm::dvec2 r0 = rightOf(glm::normalize(i == 0 ? p[1] - p[0] : p[i] - p[i - 1]));
        glm::dvec2 n = r0;
        if (i > 0 && i + 1 < p.size()) {


            const auto r1 = rightOf(glm::normalize(p[i+1] - p[i]));
            const auto bisector = r0 + r1;
            if (glm::length(bisector) > 1e-8) {
                const auto unit = glm::normalize(bisector);
                n = unit / std::max(glm::dot(unit, r0), .5);
            }
        }
        out.push_back(p[i] + n * d);
    }
    return out;
}

std::vector<glm::dvec2> trimLine(const std::vector<glm::dvec2>& p, double from, double to) {
    Lane l;
    l.pts = p;
    measure(l);
    const double len = l.length();
    if (from + to > len - 1.0) {
        const double k = std::max(len - 1.0, 0.0) / std::max(from + to, 1e-6);
        from *= k, to *= k;
    }
    std::vector<glm::dvec2> out{l.point(from)};
    for (std::size_t i = 0; i < p.size(); ++i)
        if (l.at[i] > from && l.at[i] < len - to) out.push_back(p[i]);
    out.push_back(l.point(len - to));
    return out;
}

glm::dvec2 Lane::point(double s) const {
    if (pts.size() < 2) return pts.empty() ? glm::dvec2(0.0) : pts[0];
    s = std::clamp(s, 0.0, length());
    const std::size_t i = std::min<std::size_t>(std::size_t(std::upper_bound(at.begin(), at.end(), s) - at.begin()), pts.size() - 1);
    const double seg = at[i] - at[i - 1];
    return glm::mix(pts[i - 1], pts[i], seg > 0.0 ? (s - at[i - 1]) / seg : 0.0);
}

glm::dvec2 Lane::dir(double s) const {
    if (pts.size() < 2) return {0.0, 1.0};
    s = std::clamp(s, 0.0, length());
    std::size_t i = std::size_t(std::upper_bound(at.begin(), at.end(), s) - at.begin());
    i = std::clamp<std::size_t>(i, 1, pts.size() - 1);
    const glm::dvec2 d = pts[i] - pts[i - 1];
    return glm::length(d) > 1e-9 ? glm::normalize(d) : glm::dvec2(0.0, 1.0);
}

double laneOffset(const town::Road& road) {
    if (road.kind == town::RoadKind::Highway) return town::kHighwayLanes[1];                   
    if (road.slip) return 0.;
    if (town::esplanade::divided(road)) return town::esplanade::travel(road);
    const double quarter = road.width * 0.25;
    if (road.sidewalk <= 0.0 || road.width < town::kParkingWidth) return quarter;                        
    return std::max(std::min(quarter, road.width * 0.5 - 3.2), 1.1);                           
}

int Lanes::nearest(glm::dvec2 p, glm::dvec2 heading, double maxDist, double& s) const {
    int best = -1;
    double bestD = maxDist;
    const grid::CellCoord c = grid::cellAt(p.x, p.y);
    for (int dz = -1; dz <= 1; ++dz)
        for (int dx = -1; dx <= 1; ++dx) {
            const auto it = byCell.find(grid::key(grid::CellCoord{c.x + dx, c.z + dz}));
            if (it == byCell.end()) continue;
            for (const int li : it->second) {
                const Lane& l = lanes[std::size_t(li)];
                for (std::size_t i = 1; i < l.pts.size(); ++i) {
                    const glm::dvec2 a = l.pts[i - 1], ab = l.pts[i] - a;
                    const double len2 = glm::dot(ab, ab);
                    const double t = len2 > 0.0 ? std::clamp(glm::dot(p - a, ab) / len2, 0.0, 1.0) : 0.0;
                    const double d = glm::length(a + ab * t - p);
                    if (d >= bestD) continue;
                    if (heading != glm::dvec2(0.0) && len2 > 0.0 && glm::dot(ab, heading) < 0.3 * std::sqrt(len2)) continue;
                    bestD = d, best = li, s = l.at[i - 1] + t * std::sqrt(len2);
                }
            }
        }
    return best;
}

void stretches(const std::vector<town::Road>& roads, std::vector<Node>& nodes, std::vector<Stretch>& out) {
                                                                        
    town::JunctionMap<int> shared;
    for (const town::Road& r : roads) {
        std::vector<town::JunctionKey> mine;
        for (const glm::dvec2& p : r.pts) mine.push_back(town::JunctionKey(p));
        std::sort(mine.begin(), mine.end());
        mine.erase(std::unique(mine.begin(), mine.end()), mine.end());
        for (const auto k : mine) ++shared[k];
    }
    town::JunctionMap<int> nodeOf;
    const auto node = [&](glm::dvec2 p) {
        const auto [it, added] = nodeOf.try_emplace(town::JunctionKey(p), int(nodes.size()));
        if (added) nodes.push_back({p, 0, 0.0});
        return it->second;
    };
    for (std::size_t ri = 0; ri < roads.size(); ++ri) {
        const town::Road& r = roads[ri];
        if (r.pts.size() < 2) continue;
        std::size_t start = 0;
        for (std::size_t i = 1; i < r.pts.size(); ++i) {
            if (i + 1 < r.pts.size() && shared[town::JunctionKey(r.pts[i])] < 2) continue;
            out.push_back({ri, start, i, node(r.pts[start]), node(r.pts[i])});
            start = i;
        }
    }
    for (const Stretch& e : out)
        for (const int n : {e.n0, e.n1}) ++nodes[std::size_t(n)].degree;
}

int trafficAt(const town::Plan& plan, glm::dvec2 p) {
    const town::Region g = town::hoodAt(plan.island(), plan.hoods(), p);
    if (g.hood < 0) {
        constexpr std::array<int, std::size_t(town::District::Count)> density{6, 24, 21, 20, 18, 13, 10, 12, 10, 9};
        return density[std::size_t(plan.metro().district(p))];
    }
    const town::Neighbourhood& h = plan.hoods()[std::size_t(g.hood)];
    if (plan.frame().streaming) {
        if (h.village) return 6;
        if (h.zone==grid::Zone::Office) return 20;
        if (h.zone==grid::Zone::Industrial) return 12;
        if (h.zone==grid::Zone::Downtown) return 24;
        return h.dense ? 15 : 10;
    }
    if (h.town == 0) return h.zone == grid::Zone::Downtown || h.zone == grid::Zone::Office ? 24 : 15;
    return h.zone == grid::Zone::Downtown ? 17 : h.centreReach > 0.0 ? 10 : 6;
}

GraphRoads::GraphRoads(const town::Plan& plan, const town::RoadView* view)
    : base_(plan.roads().roads), view_(view != nullptr) {
    if (!view) return;
    local_.reserve(view->roads.size());
    original_.reserve(view->roads.size());
    for (const auto& ref : view->roads) {

        if (ref.road->width<5. && (ref.road->dirt || ref.road->kind==town::RoadKind::Collector)) continue;
        local_.push_back(*ref.road);
        original_.push_back(ref.seedId < base_.size() && &base_[std::size_t(ref.seedId)] == ref.road
                            ? int(ref.seedId) : -1);
    }
    for (std::size_t i = 0; i < local_.size(); ++i) {
        if (original_[i] < 0) continue;
        auto& road = local_[i];
        const auto id = std::size_t(original_[i]);
        std::vector<std::pair<std::size_t, glm::dvec2>> nodes;
        for (std::size_t j = 0; j < local_.size(); ++j) {
            if (original_[j] >= 0) continue;
            town::districtNodes(plan.roads(), id, local_[j], [&](std::size_t k, glm::dvec2 p) {
                nodes.emplace_back(k, p);
            });
        }
        if (nodes.empty()) continue;
        base_[id].profile();
        std::sort(nodes.begin(), nodes.end(), [&](const auto& a, const auto& b) {
            if (a.first != b.first) return a.first > b.first;
            const auto start = road.pts[a.first - 1];
            return glm::distance(a.second, start) > glm::distance(b.second, start);
        });
        for (const auto& [k, p] : nodes) town::insertNode(road, k, p);
    }
}

int GraphRoads::baseIndex(std::size_t road) const {
    return view_ ? original_[road] : int(road);
}

// Move traffic into the single lane along the same curve as the paint.
// Otherwise a two-metre junction link has to absorb a full lane change.
static void mergeLanes(std::vector<glm::dvec2>& path,const std::vector<glm::dvec2>& centre,
                       const town::Road& road,const town::Road* first,const town::Road* last) {
    if (path.size()!=centre.size() || path.size()<2) return;
    const auto shift=[&](const town::Road* other,glm::dvec2 p,glm::dvec2 q) {
        if (!other || (p!=road.pts.front() && p!=road.pts.back())) return 0.;
        const auto& pts=other->pts;
        if (p!=pts.front() && p!=pts.back()) return 0.;
        const auto v=(p==pts.front() ? pts[1] : pts[pts.size()-2])-p;
        if (glm::length(v)<1.e-6 || !town::motorwayMerge(road,*other,glm::dot(glm::normalize(v),glm::normalize(p-q)))) return 0.;
        return laneOffset(*other)/laneOffset(road)-1.;
    };
    const auto a=shift(first,centre[0],centre[1]),b=shift(last,centre.back(),centre[centre.size()-2]);
    if (!a && !b) return;
    double length=0.,arc=0.;
    for (std::size_t i=1;i<path.size();++i) length+=glm::distance(centre[i-1],centre[i]);
    // A crossing can split a long road into short traffic stretches.
    // Finish shifting before the next junction, without cutting the
    // normal run in half when only one end of this stretch merges.
    double whole=0.;
    for (std::size_t i=1;i<road.pts.size();++i) whole+=glm::distance(road.pts[i-1],road.pts[i]);
    const double run=std::min({town::kMergeRun,whole*.5,length*(a && b ? .5 : 1.)});
    std::vector<glm::dvec2> curve;
    for (std::size_t i=1;i<path.size();++i) {
        const double len=glm::distance(centre[i-1],centre[i]);
        for (double t=0.;t<len;) {
            const double s=arc+t;
            const double w=a*town::mergeWeight(s,run)+b*town::mergeWeight(length-s,run);
            curve.push_back(glm::mix(glm::mix(centre[i-1],centre[i],t/len),glm::mix(path[i-1],path[i],t/len),1.+w));
            if (s<run && a) t+=8.;
            else if (b && arc+len>length-run) t=std::max(t+8.,length-run-arc);
            else break;
        }
        arc+=len;
    }
    curve.push_back(glm::mix(centre.back(),path.back(),1.+b));
    path=std::move(curve);
}

Lanes buildLanes(const town::Plan& plan, const town::RoadView* view) {
    const GraphRoads graph(plan, view);
    const auto& roads = graph.roads();
    Lanes out;
    out.plan = &plan;
    for (const auto& r:roads) if (town::esplanade::divided(r)) {
        for (std::size_t i=1;i<r.pts.size();++i) {
            const town::esplanade::Block b(r.pts[i-1],r.pts[i],town::esplanade::curbside(r));
            if (b.active()) b.islands([&](auto strip){out.medians.push_back(strip);});
        }
    }
    std::vector<Stretch> edges;
    stretches(roads, out.nodes, edges);
    std::vector<const town::Road*> feeders(out.nodes.size());
    for (const Stretch& e : edges) {
        const double clear = roads[e.road].width * 0.5 + 2.0;
        for (const int id : {e.n0,e.n1}) {
            auto& n=out.nodes[id];
            if (n.degree==1) continue;
            if (n.degree==2 && roads[e.road].kind==town::RoadKind::Arterial) feeders[id]=&roads[e.road];
            // Keep space for the offset lanes to meet a narrower road
            // at a bend where the avenue ends.
            const double radius=n.degree==2 && !town::esplanade::divided(roads[e.road]) ? 1. : clear;
            n.radius=std::max(n.radius,radius);
        }
    }

                                                           
    std::vector<std::vector<glm::dvec2>> approaches(out.nodes.size());
    for (const auto& e : edges) {
        const auto& r = roads[e.road];
        if (!r.grade || r.slip || r.sidewalk>0.) continue;
        for (auto [n,i,j] : {std::tuple{e.n0,e.i0,e.i0+1}, std::tuple{e.n1,e.i1,e.i1-1}}) {
            auto& node = out.nodes[n];
            if (node.degree!=4) continue;
            if (r.pts[i] == r.pts[j]) continue;
            const auto v = glm::normalize(r.pts[j]-r.pts[i]);
            for (auto u : approaches[n]) {
                const auto cosine = glm::dot(v,u);
                if (cosine>.62 && cosine<.96)
                    node.radius = std::max(node.radius, std::min(17., 5.*std::sqrt((1.+cosine)/(1.-cosine))));
            }
            approaches[n].push_back(v);
        }
    }
    std::vector<std::vector<int>> arriving(out.nodes.size()), leaving(out.nodes.size());
    std::vector<std::size_t> edgeOf;
    for (std::size_t ei = 0; ei < edges.size(); ++ei) {
        const Stretch& e = edges[ei];
        const town::Road& r = roads[e.road];
        std::vector<glm::dvec2> centre(r.pts.begin() + std::ptrdiff_t(e.i0), r.pts.begin() + std::ptrdiff_t(e.i1) + 1);
        for (const bool forward : {true, false}) {
            if (!forward && r.slip) continue;
            std::vector<glm::dvec2> p = centre;
            if (!forward) std::reverse(p.begin(), p.end());
            const int from = forward ? e.n0 : e.n1, to = forward ? e.n1 : e.n0;
            Lane l;
            auto path=offsetLine(p,laneOffset(r));
            if (r.kind==town::RoadKind::Highway && (feeders[from] || feeders[to]))
                mergeLanes(path,p,r,feeders[from],feeders[to]);
            l.pts = trimLine(path, out.nodes[std::size_t(from)].radius, out.nodes[std::size_t(to)].radius);
            measure(l);
            l.node = to;
            l.speed = r.intercity ? 22.0f : speedOf(r.kind);
            l.halfWidth = r.width * 0.5;
            l.road = graph.baseIndex(e.road);
            l.motorway = r.kind==town::RoadKind::Highway && !r.slip && r.width>=2.*(town::kHighwayLanes[1]+1.5);
            const int id = int(out.lanes.size());
            arriving[std::size_t(to)].push_back(id);
            leaving[std::size_t(from)].push_back(id);
            edgeOf.push_back(ei);
            for (const grid::CellCoord c : laneCells(l)) {
                std::vector<int>& list = out.byCell[grid::key(c)];
                if (list.empty() || list.back() != id) list.push_back(id);
                if (!out.cars.contains(grid::key(c)))
                    out.cars[grid::key(c)] = trafficAt(plan, grid::cellOrigin(c) + grid::kCellSize * 0.5);
            }
            out.lanes.push_back(std::move(l));
        }
    }

                                                                                       
                                                         
    for (std::size_t n = 0; n < out.nodes.size(); ++n)
        for (const int in : arriving[n])
            for (const int outLane : leaving[n]) {
                const bool back = edgeOf[std::size_t(in)] == edgeOf[std::size_t(outLane)];
                if (back && out.nodes[n].degree > 1) continue;
                const Lane &a = out.lanes[std::size_t(in)], &b = out.lanes[std::size_t(outLane)];
                const glm::dvec2 p0 = a.pts.back(), p1 = b.pts.front();
                const glm::dvec2 d0 = a.dir(a.length()), d1 = b.dir(0.0);
                const auto& from = roads[edges[edgeOf[in]].road];
                const auto& to = roads[edges[edgeOf[outLane]].road];
                if (from.slip && to.slip && glm::dot(d0,d1)<0.) continue;
                if (((from.slip && to.kind == town::RoadKind::Highway) ||
                     (to.slip && from.kind == town::RoadKind::Highway)) && glm::dot(d0,d1)<0.) continue;
                const glm::dvec2 chord = p1 - p0;
                double reach = std::max(glm::length(chord) * 0.4, back ? 7.0 : 0.5);
                const double rightTurn = d0.x * d1.y - d0.y * d1.x;
                if (!back && rightTurn > 0.35 && glm::dot(d0,d1)>-.62 && out.nodes[n].radius > std::max(a.halfWidth, b.halfWidth) + 2.0) {


                    const double entry = (chord.x * d1.y - chord.y * d1.x) / rightTurn;
                    const double exit = (d0.x * chord.y - d0.y * chord.x) / rightTurn;
                    reach = std::max(reach, 1.12 * std::min(entry, exit));
                }
                const glm::dvec2 c0 = p0 + d0 * reach, c1 = p1 - d1 * reach;
                Lane link;
                link.link = true;
                link.node = int(n);
                for (int k = 0; k <= 8; ++k) {
                    const double t = k / 8.0, u = 1.0 - t;
                    link.pts.push_back(u * u * u * p0 + 3.0 * u * u * t * c0 + 3.0 * u * t * t * c1 + t * t * t * p1);
                }
                measure(link);
                const double turn = std::acos(std::clamp(glm::dot(d0, d1), -1.0, 1.0));
                link.speed = back ? 3.0f : float(glm::mix(9.0, 5.0, std::min(turn / 1.6, 1.0)));
                if (from.kind==town::RoadKind::Highway && to.slip) link.speed=b.speed;
                if (from.slip && to.kind==town::RoadKind::Highway) link.speed=a.speed;
                if (&from==&to && from.kind==town::RoadKind::Highway && turn<.2 &&
                    std::any_of(arriving[n].begin(),arriving[n].end(),[&](int lane) {
                        return roads[edges[edgeOf[lane]].road].slip;
                    })) link.speed=a.speed;
                link.halfWidth = std::max(a.halfWidth, b.halfWidth);
                link.next = {outLane};
                out.lanes[std::size_t(in)].next.push_back(int(out.lanes.size()));
                out.lanes.push_back(std::move(link));
            }
    return out;
}

}                      
