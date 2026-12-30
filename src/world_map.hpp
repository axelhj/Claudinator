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
    MapAtlas chart_;
    town::atlas::Camera camera_,bookmark_;
    std::shared_ptr<const WorldContent> source_;
    std::unique_ptr<MapSurface> away_;
    MapSurface* drawing_=nullptr;
    std::optional<town::Passage> trip_;
    std::optional<Point> teleport_;
    bool open_=false,pinClick_=false;
    unsigned lookingAt_=town::kRegionCount;
    town::province::Key surveyCell_{};
    Clock::time_point since_{};
    Point focus_{};

    MapSurface* surface(const town::Passage& passage) {
        const unsigned id=passage.region;
        const auto key=town::province::cell(passage.local);
        if (lookingAt_!=id || (frame_.streaming && key!=surveyCell_)) {
            surveyCell_=key;
            lookingAt_=id;
            since_=Clock::now();
        }
        if (town::province::localDestination(frame_,passage)) return &home_;
        if (!regions_) return nullptr;
        if (source_ && town::province::localDestination(source_->plan().frame(),passage)) return away_.get();
        auto frame=town::planet(frame_.worldSeed)[id];
        if (frame_.streaming) frame=town::province::window(frame,key);
        auto source=regions_->find(frame);
        if (!source) {
            // Merely sweeping past a coast must not build the continent.
            if (camera_.mpp<160. && Clock::now()-since_>=std::chrono::milliseconds(600))
                regions_->prefetch(frame);
            return nullptr;
        }
        away_=std::make_unique<MapSurface>(source->plan());
        source_=std::move(source);
        return away_.get();
    }

public:
    explicit MapView(const town::Plan& plan,RegionCache* regions=nullptr)
        : frame_(plan.frame()),regions_(regions),home_(plan) {}
    bool open() const { return open_; }
    double scale() const { return camera_.mpp; }
    town::Passage atlasPoint(Point screen) const {
        const auto size=ImGui::GetIO().DisplaySize;
        return town::locate(frame_,camera_.at(screen-Point(size.x,size.y)*.5));
    }
    bool worldOpen() const { return open_ && !drawing_; }
    auto takeTeleport() { return std::exchange(teleport_,std::nullopt); }
    auto takeTrip() { return std::exchange(trip_,std::nullopt); }
    bool captureReady() const {
        return open_ && (drawing_ ? drawing_->captureReady(focus_,camera_.mpp) : chart_.ready());
    }

    void toggle(Point player,double height=2500.) {
        open_=!open_;
        pinClick_=false;
        lookingAt_=town::kRegionCount;
        if (open_) {
            camera_.centre=player;
            if (camera_.mpp==0. || !drawing_)
                camera_.mpp=height/std::max(1.f,ImGui::GetIO().DisplaySize.y);
            drawing_=&home_;
            focus_=player;
            bookmark_=camera_;
        }
    }

    void draw(Point player,glm::vec2 facing,const std::vector<missions::Blip>& blips,
              const std::vector<battle::MapUnit>& units,const std::vector<battle::Site>& sites) {
        if (!open_) return;
        const auto& io=ImGui::GetIO();
        const Point size(std::max(1.f,io.DisplaySize.x),std::max(1.f,io.DisplaySize.y));
        const Point pos(io.MousePos.x,io.MousePos.y);
        const bool over=ImGui::IsMousePosValid() && glm::all(glm::greaterThanEqual(pos,Point(0))) &&
                        glm::all(glm::lessThan(pos,size)) && !io.WantCaptureMouse;
        if (ImGui::IsKeyPressed(ImGuiKey_G,false)) {
            // A regional coastline can already be using the atlas texture.
            // Only a fully fitted planet should toggle back to the bookmark.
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

        const auto local=camera_.detail(frame_,size);
        const bool fits=!frame_.streaming || std::max(size.x,size.y)*(.5*camera_.mpp)<town::province::span;
        drawing_=local && fits ? surface(*local) : nullptr;
        if (!local) lookingAt_=town::kRegionCount;
        if (drawing_) {
            const bool here=drawing_==&home_;
            const auto offset=camera_.centre-local->local;
            focus_=local->local;
            std::optional<Point> point;
            if (here) point=home_.draw(focus_,camera_.mpp,pinClick_,player-offset,facing,blips,units,sites);
            else point=away_->draw(focus_,camera_.mpp,pinClick_,player-offset,facing,{},{},{});
            camera_.centre=offset+focus_;
            if (here) bookmark_=camera_;
            if (point) trip_=town::Passage{local->region,*point};
        } else {
            trip_=chart_.draw(frame_,camera_,player,facing,size,over,local && camera_.mpp<160.);
        }
        if (ImGui::IsMouseReleased(ImGuiMouseButton_Left)) pinClick_=false;
        if (trip_) {
            if (town::province::localDestination(frame_,*trip_)) {
                teleport_=trip_->local;
                trip_.reset();
            }
            open_=false;
        }
    }

    void mini(ImDrawList* dl,ImVec2 c,float r,Point player,float yaw,double range,
              const std::vector<battle::MapUnit>& units) {
        home_.mini(dl,c,r,player,yaw,range,units);
    }
};
