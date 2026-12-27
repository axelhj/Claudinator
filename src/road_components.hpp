#pragma once

#include "junction.hpp"
#include "roads.hpp"

#include <cmath>
#include <numeric>
#include <optional>
#include <unordered_map>
#include <utility>

namespace town {

class RoadComponents {
public:
    explicit RoadComponents(const RoadNet& net, const JunctionSet* excluded = nullptr) : parent_(net.roads.size()) {
        std::iota(parent_.begin(), parent_.end(), 0);
        for (std::size_t i = 0; i < net.roads.size(); ++i)
            for (const auto p : net.roads[i].pts) {
                if (excluded && excluded->contains(JunctionKey(p))) continue;
                const auto [it, inserted] = junctions_.emplace(JunctionKey(p), i);
                if (!inserted) parent_[root(i)] = root(it->second);
            }
    }

    void connect(std::size_t i, std::size_t j) { parent_[root(i)] = root(j); }

    std::size_t root(std::size_t i) {
        while (parent_[i] != i) {
            parent_[i] = parent_[parent_[i]];
            i = parent_[i];
        }
        return i;
    }

    std::optional<std::size_t> rootAt(glm::dvec2 p) {
        const auto it = junctions_.find(JunctionKey(p));
        if (it == junctions_.end()) return {};
        return root(it->second);
    }

private:
    std::vector<std::size_t> parent_;
    JunctionMap<std::size_t> junctions_;
};

inline void retainConnectedRoads(RoadNet& net, std::size_t first, std::size_t reached) {
    nodeCrossings(net, false);
    RoadComponents components(net);
    const auto root = components.root(reached);
    auto out = net.roads.begin() + std::ptrdiff_t(first);
    for (std::size_t i = first; i < net.roads.size(); ++i) {
        if (components.root(i) != root) continue;
        auto road = net.roads.begin() + std::ptrdiff_t(i);
        if (out != road) *out = std::move(*road);
        ++out;
    }
    net.roads.erase(out, net.roads.end());
}

}
