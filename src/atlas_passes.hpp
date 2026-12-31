#pragma once

#include "atlas_network.hpp"
#include "map_passes.hpp"
#include "survey.hpp"

#include <chrono>
#include <deque>
#include <future>
#include <map>
#include <set>

namespace town::atlas {

// The continental sketch tells us which districts are worth surveying,
// never where to land. Publish only actual, road-connected passes.
class ScenicRoutes {
    using Point=glm::dvec2;
    using Key=province::Key;
    using Tile=std::tuple<unsigned,int,int>;
    using Passes=std::vector<MapPass>;
    using Clock=std::chrono::steady_clock;
    static constexpr int limit=192;
    std::map<Tile,Passes> known_;
    std::deque<Tile> order_;
    std::deque<Tile> waiting_;
    std::shared_ptr<Survey> active_;
    std::future<Passes> pending_;
    Tile job_{};
    Camera last_{};
    Clock::time_point changed_{};

    void save(Tile key,Passes passes) {
        if (known_.contains(key)) return;
        if (known_.size()>=limit) {
            known_.erase(order_.front());
            order_.pop_front();
        }
        order_.push_back(key);
        known_.emplace(key,std::move(passes));
    }

public:
    ~ScenicRoutes() { cancel(); }
    void cancel() {
        if (active_) active_->cancel();
        waiting_.clear();
        last_.mpp=0.;
    }

    void include(const Plan& plan) {
        const auto& f=plan.frame();
        if (!f.streaming) return;
        const MapPasses passes(plan);
        const auto first=province::first(f),last=province::last(f);
        for (int y=first.y;y<=last.y;++y) for (int x=first.x;x<=last.x;++x) {
            Passes local;
            for (const auto& pass:passes.all) if (province::cell(pass.at)==Key(x,y)) local.push_back(pass);
            save({f.id,x,y},std::move(local));
        }
    }

    static Passes survey(RegionFrame f,std::shared_ptr<Survey> work) {
        try {
            return MapPasses::survey(f,work.get());
        } catch (const Survey::Aborted&) { return {}; }
    }

    // Sample one mountainous district per screen sector first. This
    // limits the work even at 4K. On closer views survey every tile.
    void request(const Network& net,Camera view,Point size) {
        waiting_.clear();
        const auto pitch=std::max(155.,std::max(size.x,size.y)/7.);
        std::set<std::pair<int,int>> choices;
        const auto margin=Point(.5*province::span/view.mpp);
        for (const auto& area:net.areas) {
            const auto p=.5*size+view.screen(area.offset+province::centre(area.key));
            if (glm::any(glm::lessThan(p,-margin)) || glm::any(glm::greaterThan(p,size+margin))) continue;
            const auto bin=Key(glm::floor(glm::clamp(p,Point(0.),size-1.)/pitch));
            const Tile tile{area.chart,area.key.x,area.key.y};
            if (province::span/view.mpp<pitch && !choices.emplace(bin.x,bin.y).second) continue;
            if (!known_.contains(tile)) waiting_.push_back(tile);
            if (waiting_.size()>=36) break;
        }
    }

    bool advance(const RegionFrame& from,const Network& net,Camera view,Point size,
                 const std::shared_ptr<const province::Continent>& continent) {
        const auto now=Clock::now();
        if (pending_.valid() && pending_.wait_for(std::chrono::seconds(0))==std::future_status::ready) {
            auto passes=pending_.get();
            if (!active_->cancelled()) save(job_,std::move(passes));
            active_.reset();
        }
        if (view.mpp!=last_.mpp || glm::distance(view.centre,last_.centre)>view.mpp*28.) {
            changed_=now;
            last_=view;
            request(net,view,size);
        }
        if (pending_.valid()) return false;
        while (!waiting_.empty() && known_.contains(waiting_.front())) waiting_.pop_front();
        if (waiting_.empty()) return true;
        if (now-changed_<std::chrono::milliseconds(240)) return false;
        job_=waiting_.front();
        waiting_.pop_front();
        const auto [id,x,y]=job_;
        const auto frame=province::around(planet(from.worldSeed)[id],province::centre({x,y}));
        active_=std::make_shared<Survey>();
        if (continent && continent->matches(frame)) active_->continent=continent;
        pending_=std::async(std::launch::async,survey,frame,active_);
        return false;
    }

    Passes visible(const RegionFrame& from,Camera view,Point size) const {
        Passes result;
        for (const auto& [key,passes]:known_) {
            const auto offset=Point(chartIndex(std::get<0>(key))-chartIndex(from.id))*kChartSpan;
            for (auto pass:passes) {
                constexpr double period=kChartSide*kChartSpan;
                pass.at+=offset;
                pass.at+=glm::round((view.centre-pass.at)/period)*period;
                if (glm::all(glm::lessThan(glm::abs(view.screen(pass.at)),size*.5))) result.push_back(pass);
            }
        }
        std::stable_sort(result.begin(),result.end(),[](auto a,auto b){return a.high>b.high;});
        return result;
    }
};

}
