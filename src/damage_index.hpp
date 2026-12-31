#pragma once

#include "save_data.hpp"
#include "regions.hpp"

#include <algorithm>
#include <bit>
#include <limits>
#include <unordered_map>
#include <unordered_set>

namespace saves {

inline std::size_t objects(const Cell& c) {
    const auto& d=c.damage;
    auto n=d.buildings.size()+d.trees.size()+d.uprooted.size()+d.marks.size()+d.burntFences.size()
        +d.excavations.size()+std::popcount(d.showroomGlass)+c.panels.size();
    for (const auto& b:d.buildings) n+=b.broken.size()+b.extra.size()+b.breaches.size();
    for (const auto& w:c.glass) n+=w.panes.size();
    return std::max<std::size_t>(1,n);
}

// Retain a million individual changes, raising the limit when a timed
// sample of this save fits more into the two-second recovery allowance.
// Leave room for publishing scene snapshots and constructing physics.
struct DamageBudget {
    static constexpr std::size_t minimum=1'000'000;
    std::size_t limit=minimum;
    void measure(std::size_t count,double seconds) {
        if (count<65536 || seconds<.02 || !std::isfinite(seconds)) return;
        const double estimate=1.75*double(count)/seconds;
        limit=std::size_t(std::clamp(estimate,double(minimum),double(std::numeric_limits<std::uint32_t>::max())));
    }
};

// Include one surrounding 16 km band even for a continuous chain of
// crown transfers. An active cell must keep all previous damage ahead.
class FireReserve {
    static constexpr int side=64;
    static_assert(side*grid::kCellSize>24.*(1.+fire::kWildfireLife/27.));
    std::unordered_set<std::uint64_t> seen_,covered_;
public:
    void protect(grid::CellCoord c) {
        if (std::abs(double(c.x))>town::kChartHalfCells+2. || std::abs(double(c.z))>town::kChartHalfCells+2.) return;
        const auto x=grid::floorDiv(c.x,side),z=grid::floorDiv(c.z,side);
        if (!seen_.insert(grid::pack(x,z)).second) return;
        for (int j=-1;j<=1;++j) for (int i=-1;i<=1;++i) covered_.insert(grid::pack(x+i,z+j));
    }
    bool contains(grid::CellCoord c) const {
        return covered_.contains(grid::pack(grid::floorDiv(c.x,side),grid::floorDiv(c.z,side)));
    }
};

class DamageIndex {
    using Coord=grid::CellCoord;
    using Key=std::uint64_t;
    static constexpr int side=16;
    static Key sector(Coord c) { return grid::pack(grid::floorDiv(c.x,side),grid::floorDiv(c.z,side)); }
    static double distance(Coord c,glm::dvec2 focus) {
        const auto d=grid::cellOrigin(c)+grid::kCellSize*.5-focus;
        return glm::dot(d,d);
    }
    struct Entry { Coord coord; std::size_t objects; };
    std::unordered_map<Key,Entry> loaded_;
    std::unordered_map<Key,std::vector<Coord>> dormant_;
    std::size_t count_=0;
public:
    DamageBudget budget;
    glm::dvec2 focus{};
    bool full() const { return count_>=budget.limit; }
    std::size_t count() const { return count_; }
    bool sleeping() const { return !dormant_.empty(); }

    void loaded(const Cell& c) {
        const auto coord=c.damage.coord;
        auto& current=loaded_[grid::key(coord)];
        count_-=current.objects;
        current={coord,objects(c)};
        count_+=current.objects;
        auto it=dormant_.find(sector(coord));
        if (it==dormant_.end()) return;
        std::erase(it->second,coord);
        if (it->second.empty()) dormant_.erase(it);
    }
    void park(Coord c) {
        auto slot=loaded_.extract(grid::key(c));
        if (slot) count_-=slot.mapped().objects;
        dormant_[sector(c)].push_back(c);
    }

    // A visible forest can reach 4.2 km. Include the distance between
    // queries and the half diagonal of a cell so scars are ready in time.
    static bool visible(Coord c,glm::dvec2 p) { return distance(c,p)<=5120.*5120.; }
    std::vector<Coord> nearby(glm::dvec2 p) const {
        std::vector<Coord> result;
        const auto centre=grid::cellAt(p.x,p.y);
        for (int j=-2;j<=2;++j) for (int i=-2;i<=2;++i) {
            const auto group=dormant_.find(sector({centre.x+i*side,centre.z+j*side}));
            if (group==dormant_.end()) continue;
            for (auto c:group->second) if (visible(c,p)) result.push_back(c);
        }
        nearest(result,p);
        return result;
    }

    static void nearest(std::vector<Coord>& cells,glm::dvec2 p) {
        std::sort(cells.begin(),cells.end(),[&](Coord a,Coord b) {
            const auto x=distance(a,p),y=distance(b,p);
            return x==y ? grid::key(a)<grid::key(b) : x<y;
        });
    }

    template<class Pinned>
    std::vector<Coord> excess(glm::dvec2 p,Pinned pinned) const {
        std::vector<Coord> far;
        if (count_<=budget.limit) return far;
        for (const auto& [key,entry]:loaded_)
            if (distance(entry.coord,p)>6144.*6144. && !pinned(key,entry.coord)) far.push_back(entry.coord);
        nearest(far,p);
        std::size_t removed=0;
        auto cut=far.size();
        while (cut>0 && count_-removed>budget.limit)
            removed+=loaded_.at(grid::key(far[--cut])).objects;
        far.erase(far.begin(),far.begin()+cut);
        return far;
    }
};

}
