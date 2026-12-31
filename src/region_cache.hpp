#pragma once

#include "regions.hpp"
#include "survey.hpp"
#include "continent.hpp"

#include <chrono>
#include <future>
#include <memory>
#include <mutex>

class WorldContent;
std::shared_ptr<const WorldContent> generateRegion(const town::RegionFrame&);

std::shared_ptr<const WorldContent> surveyRegion(const town::RegionFrame&,town::Survey&);

// The live world and one return trip share immutable geography. Rendering a
// map can observe either layout without waiting behind a cold plan build.
class RegionCache {
    using Frame=town::RegionFrame;
    using Content=std::shared_ptr<const WorldContent>;
    struct Entry {
        Frame frame{};
        Content layout;
        bool matches(const Frame& f) const {
            return layout && same(frame,f);
        }
    };
    static bool same(const Frame& a,const Frame& b) {
        return a.id==b.id && a.planetary==b.planetary && a.worldSeed==b.worldSeed &&
               a.terrainSeed==b.terrainSeed && a.population==b.population &&
               a.origin==b.origin && a.bounds.halfCells==b.bounds.halfCells &&
               a.streaming==b.streaming && a.province==b.province && a.neighbours==b.neighbours;
    }
    Entry current_,previous_;
    std::mutex mutex_;
    std::shared_ptr<town::province::Continent> continent_;
    Frame preparing_{};
    std::shared_ptr<town::Survey> survey_;
    std::shared_future<Content> pending_;

    void collect() {
        if (!pending_.valid() || pending_.wait_for(std::chrono::seconds(0))!=std::future_status::ready) return;
        auto work=std::move(pending_);
        auto result=work.get();
        if (result && !current_.matches(preparing_) && !previous_.matches(preparing_))
            previous_={preparing_,std::move(result)};
        survey_.reset();
    }
public:
    ~RegionCache() { if (survey_) survey_->cancel(); }
    std::shared_ptr<const town::province::Continent> continent() {
        std::lock_guard lock(mutex_);
        return continent_;
    }
    using Loader=decltype(&generateRegion);
    Content get(const Frame& frame, Loader load=generateRegion) {
        std::unique_lock lock(mutex_);
        if (frame.streaming && load==generateRegion && (!continent_ || !continent_->matches(frame)))
            continent_=std::make_shared<town::province::Continent>(frame);
        collect();
        if (previous_.matches(frame)) std::swap(current_,previous_);
        if (current_.matches(frame)) return current_.layout;
        // A ticket to an island already visible on the map joins that
        // request. Never hold the cache lock while constructing a Plan.
        std::shared_future<Content> work;
        if (pending_.valid()) {
            if (same(frame,preparing_)) work=pending_;
            else survey_->cancel();
        }
        lock.unlock();
        Content result;
        if (work.valid()) result=work.get();
        if (!result) result=load(frame);
        lock.lock();
        if (previous_.matches(frame)) std::swap(current_,previous_);
        if (!current_.matches(frame)) {
            previous_=std::move(current_);
            current_={frame,std::move(result)};
        }
        collect();
        return current_.layout;
    }
    Content find(const Frame& frame) {
        std::lock_guard lock(mutex_);
        collect();
        if (current_.matches(frame)) return current_.layout;
        return previous_.matches(frame) ? previous_.layout : Content{};
    }
    std::shared_ptr<town::Survey> prefetch(const Frame& frame, Loader load=nullptr, bool journey=false) {
        std::lock_guard lock(mutex_);
        collect();
        if (current_.matches(frame) || previous_.matches(frame)) return {};
        if (pending_.valid()) {
            if (same(frame,preparing_)) return survey_;
            if (journey) survey_->cancel();
            return {};
        }
        preparing_=frame;
        survey_=std::make_shared<town::Survey>();
        if (continent_ && continent_->matches(frame)) survey_->continent=continent_;
        pending_=std::async(std::launch::async,[frame,load,survey=survey_]() -> Content {
            try {
                survey->check();
                auto result=load ? load(frame) : surveyRegion(frame,*survey);
                survey->check();
                return result;
            } catch (const town::Survey::Aborted&) { return {}; }
        }).share();
        return survey_;
    }
};
