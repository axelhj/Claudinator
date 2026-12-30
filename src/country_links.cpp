#include "country_roads.hpp"
#include "plan.hpp"
#include "rng.hpp"

#include <algorithm>
#include <cmath>

namespace town {
using Point = glm::dvec2;

std::shared_ptr<const LayoutTile> CountryRoads::village(const Plan& plan, glm::ivec2 cell) const {
    const auto tile = get(plan, cell);
    settle(plan, cell, *tile);
    if (!tile->homes) return {};
    check(plan, cell, *tile);
    return tile->connected ? tile->homes : nullptr;
}

bool CountryPad::candidate(std::uint64_t seed,glm::ivec2 cell) {
    // Mirror the same home demand draw as settle, including terminal sites.
    return Rng(rng::hash(seed,0xC017,cell.x,cell.y)).chance(.74f);
}

std::optional<CountryPad> CountryRoads::pad(const Plan& plan,glm::ivec2 cell) const {
    if (!CountryPad::candidate(plan.seed(),cell) || plan.showcase()!=Showcase::None) return {};
    const auto tile=get(plan,cell);
    settle(plan,cell,*tile);
    if (!tile->landing) return {};
    // Resolve nearby landing sites by seeded priority, along actual
    // roads. A nearby airport across a ridge cannot replace a usable pad.
    const auto rank=[&](glm::ivec2 p) { return rng::hash(plan.seed(),0xCE1A,p.x,p.y); };
    const auto priority=rank(cell);
    std::vector<std::pair<glm::ivec2,int>> queue{{cell,0}};
    for (std::size_t n=0;n<queue.size();++n) {
        const auto [p,d]=queue[n];
        auto other=get(plan,p);
        links(plan,p,*other);
        if (other->access) return {};
        if (rank(p)<priority && CountryPad::candidate(plan.seed(),p)) {
            settle(plan,p,*other);
            if (other->landing) return {};
        }
        if (d>=3) continue;
        for (auto next:other->neighbours) {
            if (std::any_of(queue.begin(),queue.end(),[&](const auto& q){ return q.first==next; })) continue;
            queue.emplace_back(next,d+1);
        }
    }
    return tile->landing;
}

bool CountryRoads::connected(const Plan& plan, glm::ivec2 cell) const {
    // A route has to reach a physical gate. Bound by hops, not by
    // visited nodes: every junction along the winning route must be
    // able to prove the same connection when streamed independently.
    constexpr int hops=12,side=2*hops+1;
    struct Step {
        glm::ivec2 cell;
        int parent,depth;
        std::shared_ptr<Survey> survey{};
    };
    std::array<Step,side*side> queue;
    std::array<bool,side*side> seen{};
    int count=1;
    queue[0]={cell,-1,0};
    seen[hops*side+hops]=true;
    // A positive value records a proven path length plus one. Negative
    // values certify only that no outlet is in the searched radius.
    // They never imply that the whole component is disconnected.
    const auto cache=[](Survey& tile,int value) {
        auto old=tile.outlet.load(std::memory_order_relaxed);
        while (value>0 ? old<=0 || value<old : old<=0 && value<old)
            if (tile.outlet.compare_exchange_weak(old,value,std::memory_order_relaxed)) break;
    };
    for (int n=0;n<count;++n) {
        auto& step=queue[n];
        auto& tile=*(step.survey=get(plan,step.cell));
        const int radius=hops-step.depth;
        const int known=tile.outlet.load(std::memory_order_relaxed);
        if (known<=-radius-1) continue;
        int distance=known>0 && known<=radius+1 ? known : 0;
        if (!distance) {
            links(plan,step.cell,tile);
            if (tile.access || pad(plan,step.cell)) distance=1;
        }
        if (distance) {
            for (int i=n;i>=0;i=queue[i].parent) cache(*queue[i].survey,distance++);
            return true;
        }
        if (!radius) continue;
        for (auto next:tile.neighbours) {
            const auto v=next-cell+hops;
            if (v.x<0 || v.y<0 || v.x>=side || v.y>=side) continue;
            const auto key=v.y*side+v.x;
            if (seen[key]) continue;
            seen[key]=true;
            queue[count++]={next,n,step.depth+1};
        }
    }
    for (int n=0;n<count;++n) cache(*queue[n].survey,queue[n].depth-hops-1);
    return false;
}

bool CountryRoads::leadsSomewhere(const Plan& plan, glm::ivec2 cell, glm::ivec2 previous) const {
    std::vector<glm::ivec2> queue{cell};
    std::vector<glm::ivec2> parents{previous};
    for (std::size_t n = 0; n < queue.size() && n < 24; ++n) {
        const auto here = queue[n];
        auto tile = get(plan, here);
        settle(plan, here, *tile);
        if (tile->access || tile->homes) return true;
        for (const auto next : tile->neighbours) {
            if (next == previous) {
                if (n != 0) return true;
                continue;
            }
            if (next == parents[n]) continue;
            if (std::find(queue.begin(),queue.end(),next)!=queue.end()) return true;
            queue.push_back(next);
            parents.push_back(here);
        }
    }
    return queue.size() > 24;
}

void CountryRoads::check(const Plan& plan, glm::ivec2 cell, Survey& tile) const {
    std::call_once(tile.routed, [&] { route(plan, cell, tile); });
    std::call_once(tile.checked, [&] {
        settle(plan, cell, tile);
        tile.connected = connected(plan, cell);
        auto& streets = tile.published.roads;
        bool keepSpur = false;
        for (const auto& road : tile.routes.roads) {
            if (road.deadEnd) {
                if (keepSpur || (tile.junction.existing && road.pts.front() == tile.junction.access))
                    streets.push_back(road);
                continue;
            }
            const auto next = layoutAt(road.pts.back());
            const bool from = tile.connected && (next == cell || leadsSomewhere(plan, cell, next));
            const bool to = next == cell ? tile.connected :
                connected(plan, next) && leadsSomewhere(plan, next, cell);
            if (!from && !to) continue;
            if (from && to) {
                streets.push_back(road);
                if (&road == &tile.routes.roads.front()) keepSpur = true;
                continue;
            }


            const auto end = from ? cell : next;
            const auto stop = get(plan, end);
            settle(plan, end, *stop);
            if (!stop->homes) continue;
            auto access = road;
            if (!from) std::reverse(access.pts.begin(), access.pts.end());
            auto& line = access.pts;
            const double reach = stop->homes->hoods.front().reach;
            auto last = std::find_if(line.begin(), line.end(), [&](Point p) {
                return glm::distance(line.front(), p) > reach + 20.0;
            });
            if (last == line.end()) continue;
            line.erase(last + 1, line.end());
            access.deadEnd = true;
            streets.push_back(std::move(access));
        }
        if (tile.connected && tile.homes)
            for (const auto& street : tile.homes->streets.roads) streets.push_back(street);
    });
}

void CountryRoads::append(const Plan& plan, RoadView& view, Point lo, Point hi) const {
    if (plan.showcase() == Showcase::None) collect(plan, view, lo, hi, false);
}

void CountryRoads::collect(const Plan& plan, RoadView& view, Point lo, Point hi, bool raw) const {
    const auto first = layoutAt(lo) - 1, last = layoutAt(hi) + glm::ivec2(1, 0);
    for (int z = first.y; z <= last.y; ++z)
        for (int x = first.x; x <= last.x; ++x) {
            const auto tile = get(plan, {x, z});
            std::call_once(tile->routed, [&] { route(plan, {x, z}, *tile); });
            if (!raw) {
                // Publication only removes or shortens routes. A village
                // street can be added, but must fit its own layout tile.
                // Avoid walking the whole connected network to validate a
                // lane that could never appear in this narrow query.
                const auto touches=[&](const RoadNet& net) {
                    for (const auto& road:net.roads) {
                        for (std::size_t k=1;k<road.pts.size();++k) {
                            const auto a=road.pts[k-1],b=road.pts[k];
                            if (glm::all(glm::greaterThanEqual(glm::max(a,b),lo)) &&
                                glm::all(glm::lessThanEqual(glm::min(a,b),hi))) return true;
                        }
                    }
                    return false;
                };
                if (!touches(tile->routes)) {
                    const auto origin=Point(x,z)*kLayoutSize;
                    if (glm::any(glm::greaterThan(origin,hi)) ||
                        glm::any(glm::lessThan(origin+kLayoutSize,lo))) continue;
                    settle(plan,{x,z},*tile);
                    if (!tile->homes || !touches(tile->homes->streets)) continue;
                }
                check(plan, {x, z}, *tile);
            }
            const auto& net = raw ? tile->routes : tile->published;
            const auto before = view.roads.size();
            for (std::size_t i = 0; i < net.roads.size(); ++i) {
                const auto& road = net.roads[i];
                for (std::size_t j = 1; j < road.pts.size(); ++j) {
                    auto a = road.pts[j - 1], b = road.pts[j];
                    if (!cropLine(a, b, lo, hi)) continue;
                    view.roads.push_back({&road, rng::hash(plan.seed(), 0xC015, x, z, i)});
                    break;
                }
            }
            if (view.roads.size() != before) view.tiles.emplace_back(tile, &net);
        }
}
}
