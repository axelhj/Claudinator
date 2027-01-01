#pragma once

#include "atlas_passes.hpp"
#include "atlas_roads.hpp"
#include "map_legend.hpp"
#include "map_symbol_limits.hpp"

class MapNetwork {
    using Net=town::atlas::Network;
    using Point=glm::dvec2;
    using Camera=town::atlas::Camera;
    using Frame=town::RegionFrame;
    using Survey=town::atlas::ScenicRoutes;
    using Pass=town::MapPass;
    std::shared_ptr<Net::Cache> cache_;
    std::future<Net> pending_;
    std::stop_source stop_{std::nostopstate};
    std::optional<Net> network_;
    Net query_;
    Net::Loaded loaded_;
    Survey passes_;
    std::vector<Pass> marks_;
    Camera painted_{};

    static ImVec2 xy(Point p) { return {float(p.x),float(p.y)}; }
    void lines(Camera view,Point size,ImDrawList* dl) const {
        const auto half=size*.5;
        const double pitch=town::province::span/view.mpp;
        const float strength=float(glm::smoothstep(6.,35.,pitch));
        const auto rail=IM_COL32(23,39,56,145+int(97*strength));
        const auto highway=IM_COL32(255,154,42,204+int(46*strength));
        const auto trim=IM_COL32(51,30,17,144);
        for (auto part:{Net::Road,Net::Highway,Net::Rail}) for (const auto& line:network_->lines) {
            if (line.kind!=part || (!line.main && pitch<100.)) continue;
            if (part==Net::Road && pitch<31.) continue;
            if (!line.trunk && pitch<14.) continue;
            const auto a=half+view.screen(line.a),b=half+view.screen(line.b);
            if (glm::any(glm::lessThan(glm::max(a,b),Point(-3.))) ||
                glm::any(glm::greaterThan(glm::min(a,b),size+3.))) continue;
            if (part==Net::Road) {
                dl->AddLine(xy(a),xy(b),IM_COL32(255,213,147,line.main?190:114),1.2f);
            } else if (part==Net::Highway) {
                if (pitch>15.) dl->AddLine(xy(a),xy(b),trim,1.8f+strength);
                dl->AddLine(xy(a),xy(b),highway,1.22f+.5f*strength);
            } else {
                dl->AddLine(xy(a),xy(b),rail,1.3f+strength);
                const auto length=glm::distance(a,b);
                if (length<4.) continue;
                const auto direction=(b-a)/length;
                // Clip long strokes before adding railway dashes. A
                // freshly opened street map can be metres per pixel.
                const auto along=glm::dot(half-a,direction);
                const auto reach=glm::length(half)+8.;
                for (double d=std::max(0.,8.*std::floor((along-reach)/8.));d<std::min(length,along+reach);d+=8.)
                    dl->AddLine(xy(a+d*direction),xy(a+std::min(d+4.,length)*direction),IM_COL32(217,243,250,215));
            }
        }
    }

public:
    ~MapNetwork() { cancel(); }
    void cancel() {
        if (pending_.valid()) stop_.request_stop();
        passes_.cancel();
        marks_.clear();
    }
    void include(const town::Plan& plan) {
        passes_.include(plan);
        town::atlas::includeRoads(loaded_,plan);
        if (pending_.valid()) stop_.request_stop();
        network_.reset();
    }

    bool draw(const Frame& f,Camera view,Point size,ImDrawList* dl,
              const std::shared_ptr<const town::province::Continent>& continent,bool settled) {
        if (!f.streaming || !Net::enabled(view,size)) { cancel(); return true; }
        if (pending_.valid()) {
            if (pending_.wait_for(std::chrono::seconds(0))==std::future_status::ready) {
                auto result=pending_.get();
                if (!stop_.stop_requested()) network_=std::move(result);
            } else if (glm::any(glm::greaterThan(glm::abs(view.centre-query_.centre),query_.half)) ||
                       glm::any(glm::greaterThan(size*view.mpp*.5,query_.half*1.6))) stop_.request_stop();
        }
        const bool current=network_ && network_->covers(view,size) &&
            glm::all(glm::lessThan(network_->half,size*view.mpp*1.7));
        if (!current && !pending_.valid()) {
            if (!cache_) cache_=std::make_shared<Net::Cache>();
            query_=Net::viewport(view,size);
            stop_=std::stop_source{};
            pending_=std::async(std::launch::async,Net::make,f,view,size,cache_,continent,stop_.get_token(),loaded_);
        }
        if (network_) lines(view,size,dl);
        if (!current || !settled) return false;
        // Loading visible streets takes priority over background excursions.
        if (view.mpp<420.) return true;
        return passes_.advance(f,*network_,view,size,continent) || marks_.size()>=5;
    }

    void mark(const Frame& f,Camera view,Point size,ImDrawList* dl,town::atlas::SymbolLayout& layout) {
        marks_.clear();
        painted_=view;
        if (!Net::enabled(view,size)) return;
        for (auto pass:passes_.visible(f,view,size)) {
            const auto p=size*.5+view.screen(pass.at);
            if (!layout.reserve(p,9.)) continue;
            mapkey::mountain(dl,xy(p));
            marks_.push_back(pass);
            if (marks_.size()>=32) break;
        }
    }

    std::span<const Pass> marks() const { return marks_; }

    const Pass* under(Camera view,Point point) const {
        if (view.mpp!=painted_.mpp || view.centre!=painted_.centre) return nullptr;
        for (const auto& pass:marks_)
            if (glm::distance(pass.at,point)<10.*view.mpp) return &pass;
        return nullptr;
    }
};
