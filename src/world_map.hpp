#pragma once

#include "map_atlas.hpp"
#include "map_view.hpp"
#include "province_survey.hpp"
#include "region_cache.hpp"
#include "world.hpp"

class MapView {
    using Point=glm::dvec2;
    using Clock=std::chrono::steady_clock;
    const town::RegionFrame frame_;
    RegionCache* regions_;
    MapSurface home_;
    std::size_t nextFront_=0;
    MapAtlas chart_;
    town::atlas::Camera camera_,bookmark_;
    town::atlas::Pin pin_;
    std::shared_ptr<const WorldContent> source_;
    std::optional<town::RegionFrame> requested_;
    std::unique_ptr<MapSurface> away_;
    struct Retired {
        std::shared_ptr<const WorldContent> source;
        std::unique_ptr<MapSurface> map;
    };
    std::vector<Retired> retired_;
    MapSurface* drawing_=nullptr;
    std::optional<town::Passage> trip_;
    std::optional<Point> teleport_;
    bool open_=false,pinClick_=false;
    unsigned lookingAt_=town::kRegionCount;
    town::province::Key surveyCell_{};
    Clock::time_point since_{};
    Point focus_{};

    void collect() {
        // Retiring a surface must not join its pending async work on a
        // pan. The plan stays alive until every reader has finished.
        std::erase_if(retired_,[](const auto& entry){return entry.map->idle();});
    }
    bool streetScale() const { return camera_.mpp<(frame_.streaming ? 420. : 160.); }

    MapSurface* surface(const town::Passage& passage,Point half) {
        const unsigned id=passage.region;
        const auto key=town::province::cell(passage.local);
        if (lookingAt_!=id || (frame_.streaming && key!=surveyCell_)) {
            surveyCell_=key;
            lookingAt_=id;
            since_=Clock::now();
        }
        if (town::atlas::coversView(frame_,passage,half)) return &home_;
        if (!regions_) return nullptr;
        if (source_ && town::atlas::coversView(source_->plan().frame(),passage,half)) return away_.get();
        auto frame=town::planet(frame_.worldSeed)[id];
        if (frame_.streaming) frame=town::atlas::viewportFrame(frame,passage.local,half);
        auto source=regions_->find(frame);
        // The user may zoom in while a wider survey finishes. A map
        // can use the completed work without changing the travel key.
        if (!source && requested_ && (requested_->province!=frame.province || requested_->neighbours!=frame.neighbours)
                    && town::atlas::coversView(*requested_,passage,half))
            source=regions_->find(*requested_);
        if (!source) {
            if (streetScale() && Clock::now()-since_>=std::chrono::milliseconds(420) && regions_->prefetch(frame))
                requested_=frame;
            return nullptr;
        }
        requested_.reset();
        if (away_ && !away_->idle()) {
            away_->releaseImages();
            retired_.push_back({std::move(source_),std::move(away_)});
        }
        away_=std::make_unique<MapSurface>(source->plan());
        source_=std::move(source);
        chart_.include(frame_,source_->plan());
        return away_.get();
    }

public:
    explicit MapView(const town::Plan& plan,RegionCache* regions=nullptr)
        : frame_(plan.frame()),regions_(regions),home_(plan) { chart_.include(frame_,plan); }
    bool open() const { return open_; }
    void inheritPin(const MapView& previous) { pin_=previous.pin_; }
    double scale() const { return camera_.mpp; }
    town::Passage atlasPoint(Point screen) const {
        const auto size=ImGui::GetIO().DisplaySize;
        return town::locate(frame_,camera_.at(screen-Point(size.x,size.y)*.5));
    }
    bool worldOpen() const { return open_ && !drawing_; }
    std::optional<Point> passCursor() const {
        const auto size=ImGui::GetIO().DisplaySize;
        for (auto pass:chart_.passes()) {
            const auto local=town::locate(frame_,pass.at);
            if (!town::province::localDestination(frame_,local))
                return camera_.screen(pass.at)+Point(size.x,size.y)*.5;
        }
        return {};
    }
    auto takeTeleport() { return std::exchange(teleport_,std::nullopt); }
    auto takeTrip() { return std::exchange(trip_,std::nullopt); }
    bool captureReady() const {
        return open_ && (drawing_ ? drawing_->captureReady(focus_,camera_.mpp) : chart_.ready());
    }

    void toggle(Point player,double height=2500.) {
        open_=!open_;
        if (!open_) chart_.cancelSurvey();
        pinClick_=false;
        lookingAt_=town::kRegionCount;
        if (open_) {
            chart_.prefetch(frame_,regions_ ? regions_->continent() : nullptr);
            camera_.centre=player;
            if (camera_.mpp==0. || !drawing_)
                camera_.mpp=height/std::max(1.f,ImGui::GetIO().DisplaySize.y);
            drawing_=&home_;
            focus_=player;
            bookmark_=camera_;
        }
    }

    void draw(Point player,glm::vec2 facing,const std::vector<missions::Blip>& blips,
              const std::vector<battle::MapUnit>& units,const std::vector<battle::Site>& sites,
              std::span<const Point> police) {
        if (!open_) return;
        collect();
        const auto& io=ImGui::GetIO();
        const Point size(std::max(1.f,io.DisplaySize.x),std::max(1.f,io.DisplaySize.y));
        const Point pos(io.MousePos.x,io.MousePos.y);
        const bool over=ImGui::IsMousePosValid() && glm::all(glm::greaterThanEqual(pos,Point(0))) &&
                        glm::all(glm::lessThan(pos,size)) && !io.WantCaptureMouse;
        if (ImGui::IsKeyPressed(ImGuiKey_G,false)) {
            if (camera_.full(size)) camera_=bookmark_;
            else { bookmark_=camera_; camera_.fit(frame_,size); }
        }
        if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) pinClick_=over;
        if (ImGui::IsMouseDragging(ImGuiMouseButton_Left,4.f)) {
            pinClick_=false;
            camera_.centre-=Point(io.MouseDelta.x,io.MouseDelta.y)*camera_.mpp;
            camera_.mpp=std::min(camera_.mpp,camera_.limit(size)*.999);
        }
        camera_.zoom(frame_,size,over ? pos-size*.5 : Point(0),io.MouseWheel);

        if (ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
            const auto drag=ImGui::GetMouseDragDelta(ImGuiMouseButton_Left,4.f);
            if (pinClick_ && over && drag.x==0.f && drag.y==0.f)
                pin_.toggle(frame_,camera_,size,chart_.snap(camera_,pos-size*.5));
            pinClick_=false;
        }
        if (!sites.empty() && ImGui::IsKeyPressed(ImGuiKey_B,false)) {
            camera_.centre=sites[nextFront_%sites.size()].centre;
            nextFront_=(nextFront_+1)%sites.size();
            camera_.mpp=1500./size.y;
        }
        // Even from the planetary sheet let the local shortcut handler
        // cycle the actual playable airfields, including deferred indices.
        if (!drawing_ && io.KeyShift && ImGui::IsKeyPressed(ImGuiKey_A,false))
            camera_={player,2000./size.y};
        const bool islands=home_.islands(camera_.centre,camera_.mpp,size);
        const auto local=camera_.detail(frame_,size);
        const bool fits=!frame_.streaming || std::max(size.x,size.y)*(.5*camera_.mpp)<town::province::span;
        drawing_=local && fits ? surface(*local,.5*size*camera_.mpp) : nullptr;
        if (!local) lookingAt_=town::kRegionCount;
        if (drawing_) {
            chart_.cancelSurvey();
            const bool here=drawing_==&home_;
            const auto offset=camera_.centre-local->local;
            focus_=local->local;
            const auto preview=[&](ImDrawList* dl,Point centre,double mpp) {
                return chart_.preview(frame_,{centre+offset,mpp},size,dl);
            };
            std::optional<Point> point;
            const auto mark=pin_.local(local->region);
            // Another mask of the current region still uses the active
            // simulation's player, missions and front markers.
            if (local->region==frame_.id)
                point=drawing_->draw(focus_,camera_.mpp,mark,player,facing,blips,units,sites,{police},preview);
            else point=drawing_->draw(focus_,camera_.mpp,mark,player-offset,facing,{},{},{},{police,offset},preview);
            camera_.centre=offset+focus_;
            if (here) bookmark_=camera_;
            if (point) trip_=town::Passage{local->region,*point};
        } else {
            const auto mark=pin_.at(frame_,camera_.centre,camera_.full(size));
            trip_=chart_.draw(frame_,camera_,player,facing,size,over,local && fits && streetScale(),{police},mark,sites,islands);
        }
        if (trip_) {
            if (town::province::localDestination(frame_,*trip_)) {
                teleport_=trip_->local;
                trip_.reset();
            }
            open_=false;
            chart_.cancelSurvey();
        }
    }

    void mini(ImDrawList* dl,ImVec2 c,float r,Point player,float yaw,double range,
              const std::vector<battle::MapUnit>& units,std::span<const Point> police) {
        collect();
        home_.mini(dl,c,r,player,yaw,range,units,{police},pin_.at(frame_,player));
    }
};
