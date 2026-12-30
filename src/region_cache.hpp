#pragma once

#include "regions.hpp"

#include <chrono>
#include <future>
#include <memory>
#include <mutex>

class WorldContent;
std::shared_ptr<const WorldContent> generateRegion(const town::RegionFrame&);

// Owned by one game launcher and shared with its ocean prefetch. Keep
// only the current and previous immutable layouts. Each trip constructs
// fresh streaming workers, damage history, collision and gameplay state.
class RegionCache {
    struct Entry {
        town::RegionFrame frame{};
        std::shared_ptr<const WorldContent> layout;
        bool matches(const town::RegionFrame& f) const {
            return layout && frame.id==f.id && frame.planetary==f.planetary && frame.worldSeed==f.worldSeed &&
                   frame.terrainSeed==f.terrainSeed && frame.population==f.population &&
                   frame.origin==f.origin && frame.bounds.halfCells==f.bounds.halfCells;
        }
    };
    Entry current_,previous_;
    std::mutex mutex_;
    std::future<void> pending_;
public:
    using Loader=decltype(&generateRegion);
    std::shared_ptr<const WorldContent> get(const town::RegionFrame& frame, Loader load=generateRegion) {
        std::lock_guard lock(mutex_);
        if (previous_.matches(frame)) std::swap(current_,previous_);
        if (!current_.matches(frame)) {
            previous_=std::move(current_);
            current_={frame,load(frame)};
        }
        return current_.layout;
    }
    void prefetch(const town::RegionFrame& frame) {
        if (pending_.valid()) {
            if (pending_.wait_for(std::chrono::seconds(0))!=std::future_status::ready) return;
            pending_.get();
        }
        std::unique_lock lock(mutex_,std::try_to_lock);
        if (!lock || current_.matches(frame) || previous_.matches(frame)) return;
        pending_=std::async(std::launch::async,[this,frame] {
            std::lock_guard worker(mutex_);
            if (current_.matches(frame) || previous_.matches(frame)) return;
            previous_={frame,generateRegion(frame)};
        });
    }
};
