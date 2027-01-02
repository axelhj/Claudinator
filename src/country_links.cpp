#include "country_survey.hpp"
#include "plan.hpp"
#include "rng.hpp"

#include <algorithm>
#include <cmath>

namespace town {
using Point = glm::dvec2;

// All owners offer their terrain-checked routes before either end chooses.
// Only inspect immutable offers here. A neighbour can be filtering its own
// road geometry on another streaming thread.
void CountryRoads::select(const Plan& plan,glm::ivec2 cell,Survey& tile) const {
    std::call_once(tile.selected,[&] {
        const auto& j=tile.junction;
        std::vector<Point> directions;
        if (j.existing && j.access==j.at) directions=permanentApproaches(plan.roads(),j.at);
        struct Arm { glm::ivec2 other; Point dir; double cost; };
        std::vector<Arm> arms;
        for (const auto offset:{glm::ivec2(0,0),{-1,0},{0,-1},{-1,-1},{1,-1}}) {
            const auto owner=cell+offset;
            const auto adjacent=owner==cell ? nullptr : get(plan,owner);
            auto& source=adjacent ? *adjacent : tile;
            std::call_once(source.proposed,[&] { propose(plan,owner,source); });
            for (const auto& offer:source.offers) {
                if (owner==cell) arms.push_back({offer.next,offer.from,offer.cost});
                else if (offer.next==cell) arms.push_back({owner,offer.to,offer.cost});
            }
        }
        if (j.existing && j.at!=j.access && !tile.routes.roads.empty()) {
            const auto& line=tile.routes.roads.front().pts;
            if (line.front()==j.access) directions.push_back(glm::normalize(line[line.size()-2]-j.at));
        }
        // Favour shorter links and well-separated approaches. Count both
        // sides of an existing through road before filling the four places.
        while (!arms.empty() && directions.size()<4) {
            const auto cost=[&](const Arm& arm) {
                double nearest=-1.;
                for (auto d:directions) nearest=std::max(nearest,glm::dot(d,arm.dir));
                return arm.cost*(1.+.45*nearest+2.*glm::smoothstep(.65,.97,nearest));
            };
            const auto pick=std::min_element(arms.begin(),arms.end(),[&](const auto& a,const auto& b) {
                return cost(a)<cost(b);
            });
            tile.accepted.push_back(pick->other);
            directions.push_back(pick->dir);
            arms.erase(pick);
        }
        if (!j.existing && directions.size()==2 && glm::dot(directions[0],directions[1])>-.98 &&
            glm::dot(directions[0],directions[1])<.97)
            tile.tangent=glm::normalize(directions[0]-directions[1]);
        tile.spare=directions.size()<4;
    });
}

void CountryRoads::links(const Plan& plan, glm::ivec2 cell, Survey& tile) const {
    std::call_once(tile.linked, [&] {
        const auto& j = tile.junction;
        if (j.density <= 0.0 || plan.showcase() != Showcase::None) return;
        tile.access = j.existing && j.at == j.access;
        for (const auto offset : {glm::ivec2(0, 0), {-1, 0}, {0, -1}, {-1, -1}, {1, -1}}) {
            const auto owner = cell + offset;
            const auto source = get(plan, owner);
            std::call_once(source->routed, [&] { route(plan, owner, *source); });
            for (const auto& road : source->routes.roads) {
                if (road.deadEnd) continue;
                const auto a = road.pts.front(), b = road.pts.back();
                if (a != j.at && b != j.at) continue;
                const auto other = a == j.at ? b : a;
                if (j.existing && other == j.access) tile.access = true;
                else tile.neighbours.push_back(layoutAt(other));
            }
        }
    });
}

std::shared_ptr<const LayoutTile> CountryRoads::village(const Plan& plan, glm::ivec2 cell) const {
    const auto tile = get(plan, cell);
    settle(plan, cell, *tile);
    if (!tile->homes) return {};
    check(plan, cell, *tile);
    return tile->connected ? tile->homes : nullptr;
}

bool CountryPad::candidate(std::uint64_t seed,glm::ivec2 cell) {
    return Rng(rng::hash(seed,0xC017,cell.x,cell.y)).chance(.02f);
}

std::optional<CountryPad> CountryRoads::pad(const Plan& plan,glm::ivec2 cell) const {
    if (!CountryPad::candidate(plan.seed(),cell) || plan.showcase()!=Showcase::None) return {};
    const auto tile=get(plan,cell);
    settle(plan,cell,*tile);
    if (!tile->landing || connected(plan,cell)) return {};
    // A long ground route is not an air dependency. Only mark a pad
    // after proving the whole local component has no road exit. Skip
    // large networks if that proof would require a wider survey.
    const auto rank=[&](glm::ivec2 p) { return rng::hash(plan.seed(),0xCE1A,p.x,p.y); };
    const auto priority=rank(cell);
    std::vector<glm::ivec2> queue{cell};
    for (std::size_t n=0;n<queue.size();++n) {
        const auto p=queue[n];
        auto other=get(plan,p);
        links(plan,p,*other);
        if (other->access) return {};
        if (rank(p)<priority && CountryPad::candidate(plan.seed(),p)) {
            settle(plan,p,*other);
            if (other->landing) return {};
        }
        for (auto next:other->neighbours) {
            if (std::find(queue.begin(),queue.end(),next)!=queue.end()) continue;
            if (queue.size()>=48) return {};
            queue.push_back(next);
        }
    }
    return tile->landing;
}

bool CountryRoads::connected(const Plan& plan, glm::ivec2 cell) const {
    // A route has to reach a physical gate. Bound by hops, not by
    // visited nodes: every junction along the winning route must be
    // able to prove the same connection when streamed independently.
    // Reserve the fourteenth hop for the last public road connector.
    constexpr int hops=13,side=2*hops+1;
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
    // A tile surrounded entirely by wilderness cannot reach a
    // permanent junction within the search radius. Avoid planning
    // hundreds of speculative lanes per empty map tile.
    auto root=get(plan,cell);
    if (!root->outlet.load(std::memory_order_relaxed)) {
        const auto centre=layoutCentre(cell);
        const auto& net=plan.roads();
        const double radius=(hops+.5)*kLayoutSize;
        bool possible=false;
        for (std::size_t k=0;k<net.roads.size() && !possible;++k) {
            if (!net.near(k,centre,radius) || !plan.roadHasAccess(k)) continue;
            const auto& r=net.roads[k];
            if (r.hood>=0 || r.kind==RoadKind::Highway || r.slip) continue;
            possible=std::any_of(r.pts.begin(),r.pts.end(),[&](Point p){
                return glm::all(glm::lessThanEqual(glm::abs(p-centre),Point(radius)));
            });
        }
        if (!possible) {
            cache(*root,-hops-1);
            return false;
        }
    }
    for (int n=0;n<count;++n) {
        auto& step=queue[n];
        auto& tile=*(step.survey=get(plan,step.cell));
        const int radius=hops-step.depth;
        const int known=tile.outlet.load(std::memory_order_relaxed);
        if (known<=-radius-1) continue;
        int distance=known>0 && known<=radius+1 ? known : 0;
        if (!distance) {
            links(plan,step.cell,tile);
            if (tile.access) distance=1;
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
        if (tile->access || (tile->homes && (connected(plan,here) || pad(plan,here)))) return true;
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
        // Ground access propagates along the road graph. A rescue
        // helicopter serves only its own tiny hamlet.
        tile.connected = tile.homes && (connected(plan,cell) || pad(plan,cell));
        auto& streets = tile.published.roads;
        bool keepSpur = false;
        for (const auto& road : tile.routes.roads) {
            if (road.deadEnd) {
                if (keepSpur || (tile.junction.existing && road.pts.front() == tile.junction.access))
                    streets.push_back(road);
                continue;
            }
            const auto next = layoutAt(road.pts.back());
            // The housing search has a finite horizon. Do not cut
            // through roads at that radius: a lane can run across
            // uninhabited fields and connect two distant districts.
            // Keep every arm of a genuine rural crossroads together.
            // Treating isolated farm lots as destinations separately
            // could publish a single road with no junction at either end.
            const auto hub=[](const Survey& t) {
                return t.neighbours.size()>=3 || (t.junction.settled && t.neighbours.size()>=2);
            };
            const auto other=get(plan,next);
            links(plan,next,*other);
            const bool through=next==cell || hub(tile) || hub(*other);
            const bool from = through || leadsSomewhere(plan, cell, next);
            const bool to = through || leadsSomewhere(plan, next, cell);
            if (!from && !to) continue;
            if (from && to) {
                streets.push_back(road);
                if (&road == &tile.routes.roads.front()) keepSpur = true;
                continue;
            }


            const auto end = from ? cell : next;
            const auto stop = get(plan, end);
            settle(plan, end, *stop);
            if (!stop->homes || (!connected(plan,end) && !pad(plan,end))) continue;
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
