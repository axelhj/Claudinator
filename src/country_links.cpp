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




bool CountryRoads::connected(const Plan& plan, glm::ivec2 cell) const {
    std::vector<glm::ivec2> queue{cell};
    int villages = 0;
    bool junction = false;
    for (std::size_t n = 0; n < queue.size() && n < 96; ++n) {
        const auto here = queue[n];
        const auto current = get(plan, here);
        settle(plan, here, *current);
        if (current->access) return true;
        if (current->homes) ++villages;
        junction |= current->neighbours.size() > 1 || (current->homes && !current->homes->streets.roads.empty());
        if (villages >= 2 && junction) return true;
        for (const auto next : current->neighbours)
            if (std::find(queue.begin(), queue.end(), next) == queue.end()) queue.push_back(next);
    }
    return false;
}



bool CountryRoads::leadsSomewhere(const Plan& plan, glm::ivec2 cell, glm::ivec2 previous) const {
    std::vector<glm::ivec2> queue{cell};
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
            if (std::find(queue.begin(), queue.end(), next) == queue.end()) queue.push_back(next);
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
            if (!tile.connected) continue;
            const auto next = layoutAt(road.pts.back());
            const bool from = next == cell || leadsSomewhere(plan, cell, next);
            const bool to = next == cell || leadsSomewhere(plan, next, cell);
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
