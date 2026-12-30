#include "intercity.hpp"
#include "crosstown.hpp"

#include "plan.hpp"
#include "noise.hpp"
#include "road_bends.hpp"
#include "highway_survey.hpp"
#include "road_seams.hpp"
#include "terrain_outer.hpp"
#include "road_components.hpp"
#include "site_clearance.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <numeric>
#include <queue>

namespace town {
namespace {
using Point = glm::dvec2;



std::vector<Point> corridor(const terrain::Island& land, Point a, Point b) {
    const auto distance = glm::distance(a, b);
    const int count = std::max(3, int(std::ceil(distance / 22000.0)));
    const auto along = (b - a) / double(count);
    const Point side(-along.y, along.x);
    const double pitch = glm::length(along);
    const int margin = std::max(6, count / 2);
    const int width = count + 2 * margin + 1;
    const auto start = margin * width + margin, goal = start + count;
    const auto position = [&](int id) {
        return a + along * double(id % width - margin) + side * double(id / width - margin);
    };
    struct Step {
        double cost = 1e20;
        int previous = -1;
        bool visited = false;
        double height = 0.;
    };
    std::vector<Step> path(width * (2 * margin + 1));
    using Entry = std::pair<double, int>;
    std::priority_queue<Entry, std::vector<Entry>, std::greater<Entry>> open;
    path[start].cost = 0;
    open.emplace(0, start);
    while (!open.empty()) {
        const auto id = open.top().second;
        open.pop();
        auto& current = path[id];
        if (current.visited) continue;
        current.visited = true;
        if (id == goal) {
            std::vector<Point> points{b};
            for (int i = current.previous; i != start; i = path[i].previous) points.push_back(position(i));
            points.push_back(a);
            std::reverse(points.begin(), points.end());
            return points;
        }
        const auto p = position(id);
        for (int z = -1; z <= 1; ++z)
            for (int x = -1; x <= 1; ++x) {
                const int next = id + z * width + x;
                if (id % width + x < 0 || id % width + x >= width || next < 0 ||
                    next >= int(path.size()) || path[next].visited) continue;
                const auto q = position(next);
                const double base = current.cost + glm::distance(p, q);
                if (path[next].cost <= base) continue;
                const double buffer = std::min(pitch * 0.55, 9500.0);
                // All approaches to this node share its shoreline and
                // height. The midpoint still depends on the incoming edge.
                if (path[next].previous<0 && next!=goal && land.shore(q)<buffer) {
                    path[next].visited=true;
                    continue;
                }
                if (land.shore((p+q)*.5)<buffer) continue;
                const double height=path[next].previous<0 ? land.ground(q) : path[next].height;
                const double cost = base + std::max(0.0, height - 90.0) * 24.0;
                if (cost >= path[next].cost) continue;
                path[next] = {cost,id,false,height};
                open.emplace(cost + 1.12 * glm::distance(q, b), next);
            }
    }
    return {};
}

// Lay broad, slow sweeps over the surveyed alignment without moving its
// contacts with cities. Keep the existing samples to bound the cost on
// thousand-kilometre motorways. Retain the survey if a bend enters a reserve.
void continentalSweeps(const Plan& plan,const SiteClearance& mask,std::vector<Point>& line) {
    std::vector<double> arc{0.};
    for (std::size_t i=1;i<line.size();++i) arc.push_back(arc.back()+glm::distance(line[i-1],line[i]));
    if (arc.back()<7400.) return;
    const auto a=line.front(),b=line.back();
    const auto turns=bends(arc.back()-3000.,Rng(rng::hash(plan.seed(),0x501D,int(a.x),int(a.y),int(b.x),int(b.y))),kTrunkBends);
    const auto& land=plan.island();
    const auto base=line;
    for (const auto& turn:turns) {
        const double start=1500.+turn.start;
        const auto first=std::size_t(std::lower_bound(arc.begin(),arc.end(),start)-arc.begin());
        const auto last=std::size_t(std::lower_bound(arc.begin(),arc.end(),start+turn.span)-arc.begin());
        if (last-first<5 || last>=arc.size()) continue;
        for (auto k=first;k<=last;++k) {
            if (k<last) {
                const auto d=base[k+1]-base[k-1];
                if (glm::length(d)>.1)
                    line[k]+=glm::normalize(Point(-d.y,d.x))*turn.at(arc[k]-1500.);
            }
            const auto mid=(line[k]+line[k-1])*.5;
            const double reach=glm::distance(line[k],mid)+24.;
            if (land.shore(mid)<reach || mask.blocked(mid,reach,reach) || plan.nearRail(mid,reach) ||
                land.reservesWater(line[k],36.) || std::abs(land.ground(line[k])-land.ground(line[k-1]))>2.*reach*kMetroHighwayGrade) {
                std::copy(base.begin()+first,base.begin()+last,line.begin()+first);
                break;
            }
        }
    }
}

std::vector<Point> alignment(const Plan& plan,const SiteClearance& mask,Point a,Point b) {
    const auto& land = plan.island();
    auto way = corridor(land, a, b);
    if (way.empty()) return {};


    const auto axis = glm::normalize(b - a);
    const Point lateral(-axis.y, axis.x);
    for (std::size_t i = 1; i + 1 < way.size(); ++i) {
        const auto p = way[i];
        const double edge = std::min({land.shore(p), glm::distance(p, a), glm::distance(p, b)});
        const double drift = 53000.0 * noise::fbm(land.seed(), p / 215000.0, 3);
        way[i] += lateral * (drift * glm::smoothstep(25000.0, 130000.0, edge));
    }
    for (int pass = 0; pass < 3; ++pass) {
        std::vector<Point> smooth{a};
        for (std::size_t i = 1; i < way.size(); ++i) {
            smooth.push_back(glm::mix(way[i - 1], way[i], 0.25));
            smooth.push_back(glm::mix(way[i - 1], way[i], 0.75));
        }
        smooth.push_back(b);
        way = std::move(smooth);
    }


    for (std::size_t i = 1; i + 1 < way.size(); ++i) {
        const auto d = way[i + 1] - way[i - 1];
        const Point n = glm::normalize(Point(-d.y, d.x));
        const double reach = std::min(550.0, glm::length(d) * 0.09);
        auto best = way[i];
        double cost = 1e15;
        for (const double sign : {0.0, -0.5, 0.5, -1.0, 1.0}) {
            const auto p = way[i] + n * (reach * sign);
            if (land.shore(p) < 150.0 || mask.onAirfield(p,350.)) continue;
            const double score = land.ground(p) + 10.0 * std::abs(sign);
            if (score < cost) {
                best = p;
                cost = score;
            }
        }
        way[i] = best;
    }
    std::vector<Point> line{a};
    for (std::size_t i = 1; i < way.size(); ++i) {
        const auto from = way[i - 1], to = way[i];
        const auto m = (to - way[i > 1 ? i - 2 : 0]) * 0.5;
        const auto n = (way[std::min(i + 1, way.size() - 1)] - from) * 0.5;
        const int steps = std::max(1, int(std::ceil(glm::distance(from, to) / 480.0)));
        for (int j = 1; j <= steps; ++j) {
            const double t = double(j) / steps, u = 1.0 - t;
            const auto p = glm::mix(from, to, t * t * (3.0 - 2.0 * t)) + (m * u - n * t) * (t * u);
            const auto mid = (line.back() + p) * 0.5;
            const double reach = glm::distance(p, mid) + 24.0;
            if (land.shore(mid) < reach || mask.blocked(mid,reach,reach) || plan.nearRail(mid, reach)) return {};
            line.push_back(p);
        }
    }
    line.back() = b;
    continentalSweeps(plan,mask,line);
    survey::bypassRidges(line,[&](Point p){return land.ground(p);},[&](Point mid,double reach){
        return land.shore(mid)>=reach && !mask.blocked(mid,reach,reach) && !plan.nearRail(mid,reach);
    });
    if (plan.frame().planetary) seams::connect(line);
    return line;
}

void publish(RoadNet& net, const std::vector<Point>& points) {

    for (std::size_t i = 0; i + 1 < points.size(); i += 32) {
        const auto last = std::min(i + 32, points.size() - 1);
        Road road{RoadKind::Highway, kHighwayWidth, 0.0, -1, false,
                  {points.begin() + i, points.begin() + last + 1}, 0, -1};
        road.continental = road.intercity = true;
        net.roads.push_back(std::move(road));
    }
}
}

void connectRemoteCities(const Plan& plan, RoadNet& net) {
    RoadComponents components(net);
    const auto& land = plan.island();


    const SiteClearance mask(plan.airfields(),plan.harbours(),560.);
    const auto island = [&](Point p) {
        const auto d=p-land.mainCentre(),axis=-land.beachDir();
        const Point local(glm::dot(d,axis),glm::dot(d,Point(-axis.y,axis.x)));
        return terrain::outer::landmass(land.seed(),land.planetary() ? terrain::outer::chartPoint(local,false) : local);
    };
    // Classify each airport and city once, before pairing terminals.
    struct Terminal { Point at; int group; };
    std::map<std::size_t,std::vector<Terminal>> terminals;
    for (const auto& city : plan.metro().metros())
        if (const auto root = components.rootAt(city.centre)) terminals[*root].push_back({city.centre,island(city.centre)});
    for (const auto& field : plan.airfields()) {
        if (field.town >= 0) continue;
        // A short airport road also serves its surrounding villages.
        // Include it even when its component has no city and lies close
        // to the chart origin. The shoreline survey still keeps islands
        // on opposite banks of the strait separate.
        if (const auto root=components.rootAt(field.accessEnd()))
            terminals[*root].push_back({field.accessEnd(),island(field.accessEnd())});
    }
    for (auto& road : net.roads) {
        if (!road.continental || road.town >= 0 || road.kind != RoadKind::Arterial || road.dirt) continue;
        if (glm::distance(road.pts.front(), road.pts.back()) < 1000.0) continue;
        road.intercity = true;
        road.width = kIntercityArterialWidth;
        if (glm::distance(road.pts.front(),road.pts.back())>8000. && road.pts.size()>=8) {
            road.kind = RoadKind::Highway;
            road.width = kHighwayWidth;
        }
    }
    struct Link {
        double distance;
        std::size_t u, v;
        Point a, b;
        int group;
    };
    std::vector<Link> links;
    for (const auto& [u, first] : terminals)
        for (const auto& [v, second] : terminals) {
            if (u >= v) continue;
            for (auto a : first)
                for (auto b : second) {
                    if (a.group!=b.group) continue;
                    const double distance=glm::distance(a.at,b.at);
                    if (distance>1000.) links.push_back({distance,u,v,a.at,b.at,a.group});
                }
        }
    std::stable_sort(links.begin(), links.end(), [](const auto& a, const auto& b) { return a.distance < b.distance; });
    std::vector<std::size_t> parent(net.roads.size());
    std::iota(parent.begin(), parent.end(), 0);
    const auto root = [&](std::size_t i) {
        while (i != parent[i]) i = parent[i];
        return i;
    };
    std::map<std::pair<std::size_t, std::size_t>, int> attempts;
    std::vector<std::pair<Point,Point>> built;
    for (const auto& link : links) {
        const auto u = root(link.u), v = root(link.v);
        if (u == v || ++attempts[{link.u, link.v}] > 8) continue;
        auto path = alignment(plan,mask,link.a,link.b);
        if (path.empty()) continue;
        publish(net, path);
        built.emplace_back(link.a, link.b);
        parent[u] = v;
    }
    // A spanning tree strands long rural routes on a single itinerary.
    // Close loops between different terminal pairs with a distinct bearing.
    std::array<int,6> extra{},tried{};
    for (const auto& link : links) {
        // Preserve the original four loops on the inner island and
        // budget a separate return route on each outlying island.
        const auto group=link.group;
        if (extra[group]>=(group==0 ? 4 : 1) || tried[group]>=10) continue;
        if (link.distance<35000. || link.distance>1100000. || root(link.u)!=root(link.v)) continue;
        const auto axis=glm::normalize(link.b-link.a);
        const auto duplicate=[&](const auto& other) {
            const auto [a,b]=other;
            if (std::abs(glm::dot(axis,glm::normalize(b-a)))<.94) return false;
            return std::min({glm::distance(link.a,a),glm::distance(link.b,b),
                             glm::distance(link.a,b),glm::distance(link.b,a)})<18000.;
        };
        if (std::any_of(built.begin(),built.end(),duplicate)) continue;
        ++tried[group];
        auto path=alignment(plan,mask,link.a,link.b);
        if (path.empty()) continue;
        publish(net,path);
        built.emplace_back(link.a,link.b);
        ++extra[group];
    }
    crosstown::add(plan,net);
}
}
