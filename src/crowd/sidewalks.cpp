#include "crowd/sidewalks.hpp"
#include "esplanade.hpp"
#include "crowd/service_walks.hpp"
#include "crowd/mews.hpp"
#include "gen/square.hpp"
#include "regional_style.hpp"
#include <set>
#include <algorithm>
#include <cmath>
namespace crowd {
namespace {
bool crosses(glm::dvec2 a, glm::dvec2 b, glm::dvec2 c, glm::dvec2 d) {
    const auto side = [](glm::dvec2 p, glm::dvec2 q, glm::dvec2 r) {
        const glm::dvec2 u = q - p, v = r - p;
        return u.x * v.y - u.y * v.x;
    };
    const double d1 = side(a, b, c), d2 = side(a, b, d), d3 = side(c, d, a), d4 = side(c, d, b);
    return ((d1 > 0) != (d2 > 0)) && ((d3 > 0) != (d4 > 0));
}
double distanceToSegment(glm::dvec2 p, glm::dvec2 a, glm::dvec2 b) {
    const glm::dvec2 ab = b - a;
    const double t = glm::dot(ab, ab) > 0.0 ? std::clamp(glm::dot(p - a, ab) / glm::dot(ab, ab), 0.0, 1.0) : 0.0;
    return glm::length(a + ab * t - p);
}
void index(traffic::Lanes& out, int id) {
    for (const glm::dvec2& q : out.lanes[std::size_t(id)].pts) {
        std::vector<int>& list = out.byCell[grid::key(grid::cellAt(q.x, q.y))];
        if (list.empty() || list.back() != id) list.push_back(id);
    }
}
int addLink(traffic::Lanes& out, glm::dvec2 a, glm::dvec2 b, int to) {
    traffic::Lane link;
    link.link = true;
    link.pts = {a, glm::length(b - a) < 1e-6 ? b + glm::dvec2(1e-3, 0.0) : b};
    traffic::measure(link);
    link.speed = kWalkSpeed;
    link.halfWidth = 0.6;
    link.next = {to};
    out.lanes.push_back(std::move(link));
    return int(out.lanes.size()) - 1;
}
int split(traffic::Lanes& out,int li,double s) {
    traffic::Lane& a = out.lanes[std::size_t(li)];
    const glm::dvec2 e = a.point(s);
    traffic::Lane b = a;
    b.pts = {e};
    std::vector<glm::dvec2> head;
    for (std::size_t i = 0; i < a.pts.size(); ++i) {
        if (a.at[i] < s) head.push_back(a.pts[i]);
        else if (a.at[i] > s) b.pts.push_back(a.pts[i]);
    }
    head.push_back(e);
    a.pts = head;
    traffic::measure(a);
    traffic::measure(b);
    a.next.clear();
    out.lanes.push_back(std::move(b));
    const int id=int(out.lanes.size())-1;
    index(out,id);
    return id;
}
void connect(traffic::Lanes& out,int a,int b) {
    const auto link=addLink(out,out.lanes[a].pts.back(),out.lanes[b].pts.front(),b);
    out.lanes[a].next.push_back(link);
}
void waterfrontLoops(const town::Plan& plan,traffic::Lanes& out,const town::RoadView& view) {
    const auto& walks=plan.waterfronts();
    std::set<unsigned> active;
    for (const auto& ref:view.roads) {
        if (ref.road->highwayRoute() || ref.road->slip) continue;
        for (const auto p:ref.road->pts) {
            const auto nearby=walks.in(grid::cellAt(p.x,p.y));
            active.insert(nearby.begin(),nearby.end());
        }
    }
    const auto lane=[&](std::vector<glm::dvec2> points,float height,double room) {
        auto& way=out.lanes.emplace_back();
        way.pts=std::move(points);
        way.speed=kWalkSpeed;
        way.halfWidth=room;
        way.deckHeight=height;
        traffic::measure(way);
        const int id=int(out.lanes.size())-1;
        index(out,id);
        return id;
    };
    for (const auto id:active) {
        if (const auto* coast=walks.ocean(id)) {
            const auto& ring=coast->ring;
            std::vector<int> loop;
            for (const int step:{1,-1}) {
                const int a=5,b=int(ring.size())-6;
                for (int i=step==1 ? a : b;i!=(step==1 ? b : a);i+=step) {
                    const auto p=ring[i].edge(step*.49);
                    const auto q=ring[i+step].edge(step*.49);
                    loop.push_back(lane({p,q},coast->height,coast->width-.8));
                    out.waterfront.push_back(loop.back());
                }
            }
            for (unsigned i=0;i<loop.size();++i) {
                const int next=loop[(i+1)%loop.size()];
                out.lanes[loop[i]].next.push_back(next);
            }
            continue;
        }
        const auto* site=walks.find(plan,id);
        if (!site) continue;
        const auto& ring=site->ring;
        const int n=int(ring.size());
        std::vector<int> forward(n,-1),back(n,-1);
        std::set<int> stops;
        for (const auto& gate:site->entrances) stops.insert(int(gate.station));
        double distance=0.;
        for (int i=0;i<n;++i) {
            if (distance>38.) stops.insert(i);
            if (stops.contains(i)) distance=0.;
            distance+=glm::length(ring[i].at-ring[(i+1)%n].at);
        }
        const auto adjacent=[&](int i,int step) {
            do i=(i+n+step)%n; while (!stops.contains(i));
            return i;
        };
        for (int i:stops) {
            const int j=adjacent(i,1);
            std::vector<glm::dvec2> pts{ring[i].at};
            int k=i;
            do {
                k=(k+1)%n;
                pts.push_back(ring[k].at);
            } while (k!=j);
            forward[i]=lane(pts,site->height,site->width-.72);
            std::reverse(pts.begin(),pts.end());
            back[j]=lane(std::move(pts),site->height,site->width-.72);
            out.waterfront.insert(out.waterfront.end(),{forward[i],back[j]});
        }
        for (const int i:stops) {
            connect(out,forward[adjacent(i,-1)],forward[i]);
            connect(out,back[adjacent(i,1)],back[i]);
        }
        for (const auto& gate:site->entrances) {
            if (!gate.sidewalk) continue;
            double s=0.;
            const int road=out.nearest(gate.end,{},2.,s);
            if (road<0 || out.lanes[road].link || s<.5 || s>out.lanes[road].length()-.5) continue;
            const int onward=split(out,road,s);
            const int i=int(gate.station);
            const int enter=lane({gate.end,ring[i].at},0.f,1.05);
            const int leave=lane({ring[i].at,gate.end},0.f,1.05);
            connect(out,road,onward);
            connect(out,road,enter);
            connect(out,enter,forward[i]);
            connect(out,enter,back[i]);
            connect(out,forward[adjacent(i,-1)],leave);
            connect(out,back[adjacent(i,1)],leave);
            connect(out,leave,onward);
        }
    }
}
void squareLoops(const town::Plan& plan, traffic::Lanes& out,const town::RoadView* view,
                 std::vector<std::shared_ptr<const town::LayoutTile>>& districts) {
    std::vector<town::Plot> squares;
    for (const auto& plot : plan.plots()) if (plot.square || plot.site==town::PublicSite::Paseo) squares.push_back(plot);
    if (view) {
        std::set<std::pair<int,int>> seen;
        for (const auto& ref : view->roads) {
            if (ref.road->hood<=0 || ref.road->pts.empty()) continue;
            const auto p=ref.road->pts.front();
            if(town::mediterraneanSun(plan,p)<.5f && plan.metro().district(p)!=town::District::Downtown &&
               plan.island().shore(p)>3000.) continue;
            const auto cell=town::layoutAt(p);
            if (!seen.emplace(cell.x,cell.y).second) continue;
            if (const auto tile=plan.layout(cell)) {
                if (!tile->plots.empty()) districts.push_back(tile);
                for (const auto& plot : tile->plots)
                    if (plot.site!=town::PublicSite::None && plot.site!=town::PublicSite::Arena)
                        squares.push_back(plot);
            }
        }
    }
    for (const auto& plot : squares) {
        const gen::SquareLayout l = gen::squareLayout(plot);
        const glm::dvec2 entry = gen::onPlot(plot, l.loops[0].front());
        std::vector<std::pair<int, double>> at;
        const grid::CellCoord c = grid::cellAt(entry.x, entry.y);
        for (int dz = -1; dz <= 1; ++dz)
            for (int dx = -1; dx <= 1; ++dx) {
                const auto it = out.byCell.find(grid::key(grid::CellCoord{c.x + dx, c.z + dz}));
                if (it == out.byCell.end()) continue;
                for (const int li : it->second) {
                    const traffic::Lane& lane = out.lanes[std::size_t(li)];
                    if (lane.link || std::any_of(at.begin(), at.end(), [&](const auto& a) { return a.first == li; })) continue;
                    double best = plot.square || plot.site==town::PublicSite::Paseo ? 6.0 : 3.2, bestS = -1.0;
                    for (double s = 0.0; s < lane.length(); s += 0.25)
                        if (const double d = glm::length(lane.point(s) - entry); d < best) best = d, bestS = s;
                    if (bestS > 1.0 && bestS < lane.length() - 1.0) at.push_back({li, bestS});
                }
            }
        if (at.empty()) continue;
        std::vector<int> onward;
        std::vector<glm::dvec2> splits;
        for (const auto& [li, s] : at) {
            splits.push_back(out.lanes[li].point(s));
            onward.push_back(split(out,li,s));
        }
        std::vector<int> loops;
        for (const std::vector<glm::dvec2>& loop : l.loops) {
            traffic::Lane w;
            w.pts = {entry};
            for (std::size_t i = 1; i + 1 < loop.size(); ++i) w.pts.push_back(gen::onPlot(plot, loop[i]));
            w.pts.push_back(entry);
            traffic::measure(w);
            w.speed = kWalkSpeed;
            w.halfWidth = 1.5;
            w.node = -1;
            out.lanes.push_back(std::move(w));
            loops.push_back(int(out.lanes.size()) - 1);
            index(out, loops.back());
            if(plot.site==town::PublicSite::Paseo) out.promenades.push_back(loops.back());
        }
        for (std::size_t k = 0; k < at.size(); ++k) {
            const int on = addLink(out, splits[k], splits[k], onward[k]);
            out.lanes[std::size_t(at[k].first)].next.push_back(on);
            for (const int loop : loops) {
                const int in = addLink(out, splits[k], entry, loop);
                out.lanes[std::size_t(at[k].first)].next.push_back(in);
                const int back = addLink(out, entry, splits[k], onward[k]);
                out.lanes[std::size_t(loop)].next.push_back(back);
            }
        }
    }
}
}
float footfall(const town::Plan& plan, glm::dvec2 p) {
    const town::Region r = plan.region(p);
    constexpr std::array<float, std::size_t(town::District::Count)> density{
        0.03f, 1.0f, 0.82f, 0.78f, 0.64f, 0.32f, 0.2f, 0.15f, 0.11f, 0.25f, 0.04f};
    float f = density[std::size_t(plan.metro().district(p))];
    if (r.hood >= 0 && !r.green) {
        if (town::cityAt(plan.hoods(), r, p)) f = 1.0f;
        else
            switch (plan.hoods()[std::size_t(r.hood)].zone) {
                case grid::Zone::Office: f = 0.45f; break;
                case grid::Zone::Industrial: f = 0.12f; break;
                default: f = 0.2f; break;
            }
    }
    const auto low=grid::cellAt(p.x-70.,p.y-70.),high=grid::cellAt(p.x+70.,p.y+70.);
    for (int z=low.z;z<=high.z;++z) for (int x=low.x;x<=high.x;++x) {
        if (plan.frame().streaming && f>.05f) {
            const auto view=plan.plotsAt({x,z});
            for (const auto& ref:view.plots)
                if ((ref.plot->square || ref.plot->site==town::PublicSite::Paseo) &&
                    glm::distance(ref.plot->centre,p)<70.) return f+.5f;
        } else for (const auto i:plan.plotsIn({x,z}))
            if (plan.plots()[i].square && glm::distance(plan.plots()[i].centre,p)<70.) return f+.5f;
    }
    return f;
}
traffic::Lanes buildSidewalks(const town::Plan& plan, const town::RoadView* view) {
    using traffic::Lane;
    const traffic::GraphRoads graph(plan, view);
    const auto& roads = graph.roads();
    traffic::Lanes out;
    out.plan = &plan;
    std::vector<traffic::Stretch> edges;
    traffic::stretches(roads, out.nodes, edges);
    std::vector<std::vector<std::size_t>> at(out.nodes.size());
    for (std::size_t e = 0; e < edges.size(); ++e)
        for (const int n : {edges[e].n0, edges[e].n1}) at[std::size_t(n)].push_back(e);
    const auto trimAt = [&](int n, std::size_t self) {
        if (town::esplanade::divided(roads[edges[self].road]))
            return town::esplanade::setback-1.6;
        if (out.nodes[std::size_t(n)].degree < 3) return 0.0;
        double t = 0.0;
        for (const std::size_t e : at[std::size_t(n)])
            if (e != self) t = std::max(t, roads[edges[e].road].width * 0.5 + roads[edges[e].road].sidewalk * 0.5);
        return t;
    };
    const auto mouth = [&](std::size_t e, int n, glm::dvec2& a, glm::dvec2& b) {
        const traffic::Stretch& s = edges[e];
        const town::Road& r = roads[s.road];
        const bool fromStart = s.n0 == n;
        a = r.pts[fromStart ? s.i0 : s.i1];
        const glm::dvec2 next = r.pts[fromStart ? s.i0 + 1 : s.i1 - 1];
        b = a + glm::normalize(next - a) * std::min(15.0, glm::length(next - a));
    };
    struct Way {
        std::size_t edge;
        int side, from, to;
    };
    std::vector<Way> ways;
    std::vector<std::vector<int>> arriving(out.nodes.size()), leaving(out.nodes.size());
    for (std::size_t e = 0; e < edges.size(); ++e) {
        const traffic::Stretch& s = edges[e];
        const town::Road& r = roads[s.road];
        if (r.sidewalk <= 0.0) continue;
        const std::vector<glm::dvec2> centre(r.pts.begin() + std::ptrdiff_t(s.i0), r.pts.begin() + std::ptrdiff_t(s.i1) + 1);
        bool planted=false;
        if (town::esplanade::divided(r)) for (auto i=s.i0;i<s.i1;++i)
            planted|=town::esplanade::Block(r.pts[i],r.pts[i+1]).active();
        for (const int side : {1, -1, 0}) {
            if (!side && !planted) continue;
            const std::vector<glm::dvec2> line = traffic::trimLine(
                traffic::offsetLine(centre, side * (r.width * 0.5 + r.sidewalk * 0.5)), trimAt(s.n0, e), trimAt(s.n1, e));
            for (const bool forward : {true, false}) {
                Lane l;
                l.pts = line;
                if (!forward) std::reverse(l.pts.begin(), l.pts.end());
                traffic::measure(l);
                l.speed = kWalkSpeed;
                l.halfWidth = side ? r.sidewalk * 0.5 : town::esplanade::walk;
                l.road = graph.baseIndex(s.road);
                l.roadSide = float(forward ? -side : side);
                const int from = forward ? s.n0 : s.n1, to = forward ? s.n1 : s.n0;
                l.node = to;
                const int id = int(out.lanes.size());
                ways.push_back({e, side, from, to});
                arriving[std::size_t(to)].push_back(id);
                leaving[std::size_t(from)].push_back(id);
                for (const glm::dvec2& q : l.pts) {
                    std::vector<int>& list = out.byCell[grid::key(grid::cellAt(q.x, q.y))];
                    if (list.empty() || list.back() != id) list.push_back(id);
                }
                out.lanes.push_back(std::move(l));
            }
        }
    }
    for (std::size_t n = 0; n < out.nodes.size(); ++n) {
        const glm::dvec2 centre = out.nodes[n].pos;
        for (const int a : arriving[n])
            for (const int b : leaving[n]) {
                const Way &wa = ways[std::size_t(a)], &wb = ways[std::size_t(b)];
                if (wa.edge == wb.edge && wa.side == wb.side) continue;
                const glm::dvec2 p0 = out.lanes[std::size_t(a)].pts.back(), p1 = out.lanes[std::size_t(b)].pts.front();
                const bool overOwn = wa.edge == wb.edge;
                if (!overOwn) {
                    // Enter and leave the median at the painted crossing.
                    if (!wa.side || !wb.side) continue;
                    const double narrow = std::min(roads[edges[wa.edge].road].width, roads[edges[wb.edge].road].width) * 0.5;
                    if (distanceToSegment(centre, p0, p1) < 0.9 * narrow) continue;
                    if (glm::length(p1 - p0) > 30.0) continue;
                }
                bool crossing = overOwn;
                for (const std::size_t e : at[n]) {
                    glm::dvec2 m0, m1;
                    mouth(e, int(n), m0, m1);
                    crossing = crossing || crosses(p0, p1, m0 + glm::normalize(m1 - m0) * 0.01, m1);
                }
                Lane link;
                link.link = true;
                link.crossing = crossing;
                link.node = int(n);
                link.pts = {p0, p1};
                if (glm::length(p1 - p0) < 1e-6) link.pts[1] += glm::dvec2(1e-3, 0.0);
                traffic::measure(link);
                link.speed = kWalkSpeed;
                link.halfWidth = 0.6;
                link.next = {b};
                out.lanes[std::size_t(a)].next.push_back(int(out.lanes.size()));
                out.lanes.push_back(std::move(link));
            }
    }
    std::vector<std::shared_ptr<const town::LayoutTile>> districts;
    squareLoops(plan,out,view,districts);
    if (view) waterfrontLoops(plan,out,*view);
    // Finish after the squares and promenades. Their street entrances
    // should never attach to an internal path behind a row of houses.
    for (const auto& tile:districts) {
        service::passages(plan,*tile,out,[&](service::Gates g,traffic::Lane passage) {
            const int onward=split(out,g.lane,g.leave);
            const int straight=split(out,g.lane,g.enter);
            connect(out,g.lane,straight);
            connect(out,straight,onward);
            const int id=int(out.lanes.size());
            out.lanes.push_back(std::move(passage));
            index(out,id);
            connect(out,g.lane,id);
            connect(out,id,onward);
        });
        mews::passages(plan,*tile,out,[&](mews::Gate a,mews::Gate b,traffic::Lane route) {
            const int straight=split(out,a.lane,a.s);
            const int onward=split(out,b.lane,b.s);
            connect(out,a.lane,straight);
            connect(out,b.lane,onward);
            const int id=int(out.lanes.size());
            out.lanes.push_back(std::move(route));
            index(out,id);
            connect(out,a.lane,id);
            connect(out,id,onward);
        });
    }
    return out;
}
}
