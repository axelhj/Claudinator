#pragma once

#include "gen/cell.hpp"
#include "gen/sandwich.hpp"

#include <algorithm>
#include <chrono>
#include <future>
#include <unordered_set>
#include <vector>

namespace town {

// The pumps at a motorway service area are 32 m to one side of the site.
inline glm::dvec2 fuelMarker(const gen::Placement& p,grid::CellCoord cell) {
    const auto at=gen::pumpOrigin(p);
    const glm::dvec2 f(p.forward), right(f.y,-f.x);
    return grid::cellOrigin(cell)+glm::dvec2(p.centre)+right*double(at.x)+f*double(at.z-7.95f);
}

// Share the station index between the rotating minimap and the full map.
// Both infill forecourts and motorway stops can be rejected during placement.
// Never mark an unbuilt candidate or ask the render thread to generate a cell.
class MapFuel {
    using Cell=grid::CellCoord;
    std::unordered_set<std::uint64_t> checked_;
    std::vector<Cell> queue_;
    std::vector<glm::dvec2> points_;
    std::future<std::vector<glm::dvec2>> pending_;
    glm::dvec2 lo_{1e9},hi_{-1e9};
    bool local_=false;

    void request(const Plan& plan,glm::dvec2 centre,glm::dvec2 half) {
        const bool local=std::max(half.x,half.y)<=9100.;
        if (local_==local && glm::all(glm::greaterThanEqual(centre-half,lo_)) &&
            glm::all(glm::lessThanEqual(centre+half,hi_)) &&
            glm::all(glm::lessThan(hi_-lo_,half*3.+1024.))) return;
        local_=local;
        lo_=centre-half-256.;
        hi_=centre+half+256.;
        if (checked_.size()>32000) {
            checked_.clear();
            points_.clear();
        }
        queue_.clear();
        const auto add=[&](Cell c) {
            if (plan.bounds().contains(c) && !checked_.contains(grid::key(c))) queue_.push_back(c);
        };
        // Include cells whose pumps project across a cell or screen boundary.
        // Generated infill uses street and city scales. At regional scale use
        // the plan's explicit plots and motorway stops, plus known locations.
        const auto lo=lo_-48., hi=hi_+48.;
        const auto first=grid::cellAt(lo.x,lo.y), last=grid::cellAt(hi.x,hi.y);
        if (local) {
            for (int z=first.z;z<=last.z;++z)
                for (int x=first.x;x<=last.x;++x) add({x,z});
        } else {
            const auto consider=[&](glm::dvec2 at) {
                if (glm::clamp(at,lo,hi)==at) add(grid::cellAt(at.x,at.y));
            };
            for (const auto& plot:plan.plots()) consider(plot.centre);
            for (const auto& stop:plan.stops()) consider(stop.centre);
        }
        std::sort(queue_.begin(),queue_.end(),[&](Cell a,Cell b) {
            const auto square=[&](Cell c) {
                const auto d=grid::cellOrigin(c)+grid::kCellSize*.5-centre;
                return glm::dot(d,d);
            };
            const auto x=square(a),y=square(b);
            return x==y ? grid::key(a)>grid::key(b) : x>y;
        });
        queue_.erase(std::unique(queue_.begin(),queue_.end()),queue_.end());
    }

public:
    bool ready() const { return queue_.empty() && !pending_.valid(); }
    const auto& visible(const Plan& plan,glm::dvec2 centre,glm::dvec2 half) {
        if (pending_.valid()) {
            if (pending_.wait_for(std::chrono::seconds(0))!=std::future_status::ready) return points_;
            const auto more=pending_.get();
            points_.insert(points_.end(),more.begin(),more.end());
        }
        request(plan,centre,half);
        if (queue_.empty()) return points_;
        // Resolve closer cells first and keep each batch short so panning or
        // leaving the region never waits on the entire island.
        std::vector<Cell> batch;
        while (!queue_.empty() && batch.size()<48) {
            auto c=queue_.back();
            queue_.pop_back();
            checked_.insert(grid::key(c));
            batch.push_back(c);
        }
        pending_=std::async(std::launch::async,[&plan,batch=std::move(batch)] {
            std::vector<glm::dvec2> out;
            for (auto c:batch) {
                // In the countryside skip farm buildings and shoreline
                // searches when there is no street plot or service site.
                if (plan.plotsAt(c).plots.empty() &&
                    std::none_of(plan.stops().begin(),plan.stops().end(),[&](const auto& s) {
                        return grid::cellAt(s.centre.x,s.centre.y)==c;
                    })) continue;
                for (const auto& b:gen::planCell(plan,c))
                    if (b.fuel) out.push_back(fuelMarker(b,c));
            }
            return out;
        });
        return points_;
    }
};
}
