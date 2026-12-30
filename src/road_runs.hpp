#pragma once

#include "roads.hpp"

#include <algorithm>
#include <vector>

namespace town {

// Temporary read-only broad phase for the many short queries made while
// fitting tracks. A road may run for hundreds of kilometres, so one box
// for the entire route is often a poor test of whether a driveway meets it.
class RoadRuns {
public:
    struct Run {
        std::size_t road;
        // Segments are [pts[k-1], pts[k]], first <= k < end.
        std::size_t first, end;
    };

    explicit RoadRuns(const RoadNet& net) {
        std::vector<Leaf> leaves;
        for (std::size_t i=0;i<net.roads.size();++i) {
            const auto& road=net.roads[i];
            const auto& pts=road.pts;
            for (std::size_t k=1;k<pts.size();) {
                // Town streets compete in nearestRoads by their original
                // bounding box. Keep these comparatively short roads whole.
                const std::size_t end=road.hood>=0 ? pts.size() : std::min(k+8,pts.size());
                RoadNet::Box bounds;
                if (road.hood>=0 && i<net.bounds.size()) bounds=net.bounds[i];
                else for (std::size_t j=k-1;j<end;++j) {
                    bounds.lo=glm::min(bounds.lo,pts[j]);
                    bounds.hi=glm::max(bounds.hi,pts[j]);
                }
                leaves.push_back({{i,k,end},bounds});
                k=end;
            }
        }
        if (!leaves.empty()) {
            nodes_.reserve(leaves.size()*2-1);
            build(leaves.data(),leaves.data()+leaves.size());
        }
    }

    template<class Visitor>
    void visit(glm::dvec2 lo,glm::dvec2 hi,Visitor visit) const {
        // The next sibling follows a whole subtree. This walk allocates
        // nothing and all batch workers can share it without a lock.
        for (std::size_t i=0;i<nodes_.size();) {
            const auto& node=nodes_[i];
            const auto& b=node.leaf.bounds;
            if (lo.x>b.hi.x || lo.y>b.hi.y || hi.x<b.lo.x || hi.y<b.lo.y) {
                i=node.after;
                continue;
            }
            if (node.leaf.run.first) visit(node.leaf.run);
            ++i;
        }
    }

private:
    struct Leaf { Run run; RoadNet::Box bounds; };
    struct Node { Leaf leaf; std::size_t after; };
    std::vector<Node> nodes_;

    void build(Leaf* begin,Leaf* end) {
        const auto i=nodes_.size();
        if (end-begin==1) {
            nodes_.push_back({*begin,i+1});
            return;
        }
        RoadNet::Box bounds;
        for (auto p=begin;p!=end;++p) {
            bounds.lo=glm::min(bounds.lo,p->bounds.lo);
            bounds.hi=glm::max(bounds.hi,p->bounds.hi);
        }
        const auto extent=bounds.hi-bounds.lo;
        const int axis=extent.x<extent.y;
        auto mid=begin+(end-begin)/2;
        std::nth_element(begin,mid,end,[axis](const Leaf& a,const Leaf& b) {
            return a.bounds.lo[axis]+a.bounds.hi[axis] < b.bounds.lo[axis]+b.bounds.hi[axis];
        });
        nodes_.push_back({{{0,0,0},bounds},0});
        build(begin,mid);
        build(mid,end);
        nodes_[i].after=nodes_.size();
    }
};

} // namespace town
