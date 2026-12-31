#pragma once

#include "map_survey.hpp"
#include "map_tiles.hpp"

#include <array>
#include <chrono>
#include <future>
#include <map>

class MapSurveyView {
    using Cell=town::atlas::SurveyCell;
    using Point=glm::dvec2;
    struct Task {
        Cell key{};
        std::future<std::vector<std::uint8_t>> result;
    };
    struct Page {
        std::unique_ptr<MapTileImage> image;
        std::uint64_t used=0;
    };
    std::array<Task,4> jobs_;
    static_assert(town::atlas::SurveyGrid::budget >= std::tuple_size_v<decltype(jobs_)>);
    std::map<Cell,Page> pages_;
    std::uint64_t frame_=0;

    static ImVec2 xy(Point p) { return {float(p.x),float(p.y)}; }
    void upload() {
        for (auto& job:jobs_) {
            if (!job.result.valid() || job.result.wait_for(std::chrono::seconds(0))!=std::future_status::ready) continue;
            auto texture=uploadMapTile(job.result.get(),Cell::width);
            if (texture) pages_.insert_or_assign(job.key,Page{std::move(texture),frame_});
        }
    }

    void request(const town::RegionFrame& frame,const std::vector<Cell>& wanted) {
        for (auto key:wanted) {
            const auto running=[](const auto& job){return job.result.valid();};
            const auto idle=std::find_if_not(jobs_.begin(),jobs_.end(),running);
            if (idle==jobs_.end()) break;
            if (std::any_of(jobs_.begin(),jobs_.end(),[&](const auto& job){return running(job) && job.key==key;}))
                continue;
            idle->key=key;
            idle->result=std::async(std::launch::async,&Cell::sample,key,frame);
        }
    }

public:
    bool draw(const town::RegionFrame& frame,const town::atlas::Camera& view,Point size,ImDrawList* dl,
              bool underlay=false) {
        ++frame_;
        upload();
        town::atlas::SurveyGrid grid(view,size);
        if (!grid.enabled) return !underlay;
        if (underlay && pages_.empty()) return false;
        grid.prepare([&](auto key){return pages_.contains(key);});
        if (underlay) {
            const auto count=(grid.last.x-grid.first.x+1)*(grid.last.y-grid.first.y+1);
            if (int(grid.visible.size())!=count) return false;
        }
        const auto screen=[&](Point p){return xy(.5*size+view.screen(p));};
        const auto tint=IM_COL32(255,255,255,int(255.*grid.opacity+.5));
        for (const auto& patch:grid.visible) {
            auto& page=pages_.at(patch.image);
            page.used=frame_;
            const auto a=patch.cell.corner(), b=a+patch.cell.size();
            dl->AddImage(page.image->id(),screen(a),screen(b),xy(patch.image.uv(a)),xy(patch.image.uv(b)),tint);
        }
        if (!underlay) request(frame,grid.missing);
        while (pages_.size()>2*town::atlas::SurveyGrid::budget) {
            const auto oldest=std::min_element(pages_.begin(),pages_.end(),
                [](const auto& a,const auto& b){return a.second.used<b.second.used;});
            pages_.erase(oldest);
        }
        return underlay || grid.ready;
    }
};
