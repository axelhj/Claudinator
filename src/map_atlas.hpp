#pragma once

#include "map_places.hpp"
#include "map_tiles.hpp"
#include "world_atlas.hpp"

#include <chrono>
#include <future>
#include <string>
#include <utility>

class MapAtlas {
    using Point=glm::dvec2;
    using Trip=town::atlas::Trip;
    static constexpr ImU32 white=IM_COL32(232,243,247,255),gold=IM_COL32(255,201,87,255),
                           teal=IM_COL32(105,230,212,255),muted=IM_COL32(147,184,199,255);
    bool showing_=false;
    std::optional<unsigned> preview_;
    std::optional<Trip> trip_;
    std::future<std::vector<std::uint8_t>> pending_;
    std::unique_ptr<MapTileImage> texture_;

    static ImVec2 xy(Point p) { return {float(p.x),float(p.y)}; }
    static void text(Point centre,double size,ImU32 ink,const std::string& str) {
        auto* font=ImGui::GetFont();
        const auto bounds=font->CalcTextSizeA(float(size),1e9f,0.f,str.c_str());
        const auto at=xy(centre-.5*Point(bounds.x,bounds.y));
        ImGui::GetForegroundDrawList()->AddText(font,float(size),at,ink,str.c_str());
    }

    void request(const town::RegionCatalogue& frames) {
        if (texture_) return;
        if (!pending_.valid())
            pending_=std::async(std::launch::async,town::atlas::coastlines,frames);
        if (pending_.wait_for(std::chrono::seconds(0))==std::future_status::ready)
            texture_=uploadMapTile(pending_.get(),town::atlas::sheet);
    }

    void chart(const town::RegionFrame& frame,Point centre,double radius,ImU32 border,bool icon=false) const {
        auto* dl=ImGui::GetForegroundDrawList();
        const auto half=icon ? Point(1) : frame.bounds.half()/frame.bounds.mapHalf();
        const Point a=centre-radius*half,b=centre+radius*half;
        const bool inset=icon && !frame.home() && !frame.desert();
        if (icon) dl->AddCircleFilled(xy(centre),float(radius),IM_COL32(19,53,78,255),64);
        else dl->AddRectFilled(xy(a),xy(b),IM_COL32(19,53,78,255));
        if (texture_) {
            const Point cell=town::atlas::cell(frame.id+(inset ? town::kRegionCount : 0));
            const auto uv=[&](Point p){return xy((cell+.5+p*(.5-.5/town::atlas::pixels))/double(town::atlas::columns));};
            if (icon) dl->AddImageRounded(texture_->id(),xy(a),xy(b),uv(-half),uv(half),white,float(radius));
            else dl->AddImage(texture_->id(),xy(a),xy(b),uv(-half),uv(half));
        }
        if (icon) dl->AddCircle(xy(centre),float(radius)+2.f,border,64,1.8f);
        else dl->AddRect(xy(a-2.),xy(b+2.),border,3.f,0,1.7f);
    }

    static std::string name(const town::RegionFrame& f) {
        return std::to_string(f.id+1)+(f.home() ? "   Home" : f.desert() ? "   Desert" :
                                      f.id==town::kMetroRegion ? "   Metro" : "   Islands");
    }

    void overview(const town::RegionCatalogue& frames,unsigned here,Point player,Point size,Point mouse,
                  Point& centre,double& mpp) {
        const town::atlas::Projection map(frames,size);
        const auto hover=map.hit(mouse);
        const double px=map.font,mid=size.x*.5;
        auto* dl=ImGui::GetForegroundDrawList();
        text({mid,size.y*.055},px*1.28,white,"WORLD   /   AIRPORTS");
        if (hover && *hover!=here) {
            const auto a=map.centre[here],b=map.centre[*hover];
            const int n=std::max(2,int(glm::distance(a,b)/(px*.75)));
            for (int k=0;k<n;++k)
                dl->AddLine(xy(glm::mix(a,b,double(k)/n)),xy(glm::mix(a,b,(k+.52)/n)),teal,1.5f);
        }
        for (const auto& frame:frames) {
            const auto c=map.centre[frame.id];
            const bool local=frame.id==here;
            const auto ink=hover==frame.id ? teal : local ? gold : white;
            chart(frame,c,map.radius,local || hover==frame.id ? ink : IM_COL32(67,112,135,255),true);
            if (local) {
                const double span=frame.home() || frame.desert() ? frame.bounds.mapHalf() : town::atlas::insetHalf;
                const auto p=xy(c+player*(map.radius/std::max(span,glm::length(player)*1.12)));
                dl->AddCircleFilled(p,6.f,IM_COL32(14,32,49,255));
                dl->AddCircleFilled(p,4.f,gold);
            }
            text(c+Point(0,map.radius+px*1.03),px,ink,name(frame));
        }
        text({mid,size.y*.918},px,hover ? teal : gold,hover ?
             "Right click to travel to airport "+name(frames[*hover]) : "Current region    "+name(frames[here]));
        text({mid,size.y*.96},px*.9,muted,"Click or zoom in to inspect     /     Right click for airport     /     G local map     /     M close");
        if (hover && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) trip_=Trip{*hover};
        else if (ImGui::GetIO().MouseWheel>0.f || (hover && ImGui::IsMouseClicked(ImGuiMouseButton_Left))) {
            if (hover.value_or(here)==here) {
                showing_=false;
                centre={};
                mpp=2.*frames[here].bounds.mapHalf()/size.y;
            } else preview_=hover;
        }
    }

    void preview(const town::RegionFrame& frame,Point size,Point mouse) {
        const Point centre=size*.5;
        const double edge=std::min(size.x,size.y),r=edge*.385,px=glm::clamp(edge*.023,12.,24.);
        text({centre.x,size.y*.061},px*1.25,white,"COASTLINE   /   "+name(frame));
        chart(frame,centre,r,teal);
        const auto point=(mouse-centre)*(frame.bounds.mapHalf()/r);
        const bool inside=glm::all(glm::lessThan(glm::abs(point),frame.bounds.half()));
        if (inside) {
            ImGui::GetForegroundDrawList()->AddCircle(xy(mouse),7.f,gold,20,2.f);
            if (ImGui::IsMouseClicked(ImGuiMouseButton_Right))
                trip_=Trip{frame.id,town::mapDestination(point,frame.bounds)};
        }
        text({centre.x,size.y*.945},px,white,"Right click to travel here     /     G or zoom out for world     /     M close");
    }

public:
    bool open() const { return showing_; }
    bool ready() const { return bool(texture_); }
    void close() { showing_=false; preview_.reset(); }
    std::optional<Trip> takeTrip() { return std::exchange(trip_,{}); }

    bool draw(const town::RegionFrame& frame,Point player,Point& centre,double& mpp,bool& open,bool& pinClick) {
        const auto& io=ImGui::GetIO();
        const Point size(std::max(1.f,io.DisplaySize.x),std::max(1.f,io.DisplaySize.y));
        const Point mouse(io.MousePos.x,io.MousePos.y);
        const bool g=ImGui::IsKeyPressed(ImGuiKey_G,false);
        if (!showing_ && !g) {
            if (io.MouseWheel==0.f) return false;
            const double limit=2.*frame.bounds.mapHalf()/size.y;
            const double zoom=std::max(.4,mpp*std::pow(.8,double(io.MouseWheel)));
            if (zoom<=limit || io.MouseWheel>0.f) {
                const double next=std::min(zoom,limit);
                if (ImGui::IsMousePosValid()) centre+=(mouse-size*.5)*(mpp-next);
                mpp=next;
                return false;
            }
        } else if (showing_ && preview_ && (g || io.MouseWheel<0.f)) preview_.reset();
        else if (showing_ && g) { close(); return false; }
        showing_=true;
        pinClick=false;
        const auto frames=town::catalogue(frame.worldSeed);
        request(frames);
        auto* dl=ImGui::GetForegroundDrawList();
        dl->AddRectFilledMultiColor({0,0},xy(size),IM_COL32(11,31,49,255),IM_COL32(12,38,57,255),
                                     IM_COL32(7,22,39,255),IM_COL32(7,22,39,255));
        const double step=size.y/12.;
        const auto grid=IM_COL32(90,148,174,25);
        for (double y=step;y<size.y;y+=step) dl->AddLine(xy({0,y}),xy({size.x,y}),grid);
        for (double x=std::fmod(size.x*.5,step);x<size.x;x+=step) dl->AddLine(xy({x,0}),xy({x,size.y}),grid);
        if (preview_) preview(frames[*preview_],size,mouse);
        else overview(frames,frame.id,player,size,mouse,centre,mpp);
        if (trip_) { open=false; close(); }
        return true;
    }
};
