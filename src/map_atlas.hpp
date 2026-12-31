#pragma once

#include "map_tiles.hpp"
#include "map_places.hpp"
#include "map_legend.hpp"
#include "province_atlas.hpp"
#include "world_atlas.hpp"
#include "hud.hpp"

#include <chrono>
#include <future>
#include <utility>

// A low-resolution sheet underlies the seamless view. A single finer
// patch follows the cursor when visiting a coast without a local plan.
class MapAtlas {
    using Point=glm::dvec2;
    using Frame=town::RegionFrame;
    using Image=std::vector<std::uint8_t>;
    struct Patch {
        static constexpr int side=384;
        unsigned region=0;
        Point centre{};
        double radius=0.;
        bool covers(unsigned id,Point focus,double r) const {
            return region==id && radius>=r && radius<r*3. &&
                   glm::all(glm::lessThanEqual(glm::abs(focus-centre)+r,Point(radius)));
        }
        Image sample(const Frame& f) const {
            Image data(4*side*side);
            town::atlas::paint(data,side,{},side,f,centre,2.*radius/side);
            return data;
        }
    };
    Patch patch_,next_;
    std::future<Image> pending_,refining_;
    std::unique_ptr<MapTileImage> texture_,detail_;
    bool ready_=false;
    using Sheet=town::province::AtlasSheet;
    std::future<Sheet> locating_;
    std::optional<Sheet> air_;

    void airports(const Frame& f,const town::atlas::Camera& view,Point size,ImDrawList* dl) {
        if (locating_.valid() && locating_.wait_for(std::chrono::seconds(0))==std::future_status::ready)
            air_=locating_.get();
        if (!air_ || !air_->covers(view,size)) {
            ready_=false;
            if (!locating_.valid()) locating_=std::async(std::launch::async,Sheet::make,f,view,size);
            if (!air_ || air_->stride!=Sheet::spacing(view.mpp)) return;
        }
        const auto screen=[&](Point p){return size*.5+view.screen(p);};
        const auto visible=[&](Point p){return p.x>=0. && p.y>=0. && p.x<=size.x && p.y<=size.y;};
        if (view.mpp<2900.) for (auto town:air_->cities) {
            const auto p=screen(town);
            if (visible(p)) dl->AddCircleFilled(xy(p),2.3f,mapkey::kVillage);
        }
        const float radius=std::clamp(float(4100./view.mpp),4.6f,9.5f);
        for (const auto& a:air_->symbols) {
            const auto p=screen(a.position);
            if (!visible(p)) continue;
            const auto colour=a.rank==3 ? mapkey::kWidebodyAirport : a.rank==2 ? mapkey::kLargeAirport : mapkey::kAirport;
            const auto mark=[&](double r,ImU32 fill) {
                dl->AddTriangleFilled(xy(p+Point(0.,-r)),xy(p+Point(.86*r,.58*r)),xy(p+Point(-.86*r,.58*r)),fill);
            };
            const float size=radius*(a.rank==1?.73f:1.f);
            mark(size+1.6f,IM_COL32(6,23,37,220));
            mark(size,colour);
        }
    }

    static ImVec2 xy(Point p) { return {float(p.x),float(p.y)}; }
    void request(const town::RegionCatalogue& frames) {
        if (texture_) return;
        if (!pending_.valid()) pending_=std::async(std::launch::async,town::atlas::coastlines,frames);
        if (pending_.wait_for(std::chrono::seconds(0))==std::future_status::ready)
            texture_=uploadMapTile(pending_.get(),town::atlas::sheet);
    }
    void refine(const Frame& f,Point centre,double radius) {
        if (refining_.valid() && refining_.wait_for(std::chrono::seconds(0))==std::future_status::ready) {
            detail_=uploadMapTile(refining_.get(),Patch::side);
            patch_=next_;
        }
        ready_=detail_ && patch_.covers(f.id,centre,radius);
        if (ready_ || refining_.valid()) return;
        next_={f.id,centre,radius*1.35};
        refining_=std::async(std::launch::async,&Patch::sample,next_,f);
    }

public:
    bool ready() const { return ready_; }
    std::optional<town::Passage> draw(const Frame& frame,const town::atlas::Camera& camera,
                    Point player,glm::vec2 facing,Point size,bool overMap,bool findingStreets,town::MapPatrol police) {
        auto frames=town::planet(frame.worldSeed);
        if (frame.streaming) for (auto& f:frames) f.streaming=true;
        request(frames);
        ready_=bool(texture_);
        auto* dl=ImGui::GetForegroundDrawList();
        const auto screen=[&](Point p){return size*.5+camera.screen(p);};
        const auto mouse=ImGui::GetIO().MousePos;
        const Point cursor=Point(mouse.x,mouse.y)-size*.5;
        const auto focus=town::locate(frame,camera.centre);
        const auto radius=.5*camera.mpp*std::max(size.x,size.y);
        const double half=.5*town::kChartSpan;
        const bool fit=camera.full(size);
        const auto middle=camera.centre-focus.local;
        const auto clicked=overMap && ImGui::IsMouseClicked(ImGuiMouseButton_Right);
        const bool hubs=camera.mpp>=9000.;
        dl->AddRectFilled({0,0},xy(size),IM_COL32(19,53,78,255));
        const auto tile=[&](unsigned id,Point pos) {
            const auto a=screen(pos-half),b=screen(pos+half);
            if (b.x<=0 || b.y<=0 || a.x>=size.x || a.y>=size.y) return;
            if (texture_) {
                const Point cell=town::atlas::cell(id);
                const auto uv=[&](double d){return xy((cell+d)/double(town::atlas::columns));};
                dl->AddImage(texture_->id(),xy(a),xy(b),uv(0.),uv(1.));
            }
        };
        // At full extent show the planet once. While panning, wrap the
        // ocean just as a flight across the same coordinates would.
        if (fit) {
            for (const auto& f:frames) tile(f.id,f.origin-frame.origin);
        } else {
            const auto reach=glm::ivec2(glm::ceil(size*(.5*camera.mpp/town::kChartSpan)));
            for (int y=-reach.y;y<=reach.y;++y) for (int x=-reach.x;x<=reach.x;++x) {
                const auto p=middle+Point(x,y)*town::kChartSpan;
                tile(town::locate(frame,p).region,p);
            }
        }
        if (radius<half*.65 && glm::all(glm::lessThan(glm::abs(focus.local)+radius,Point(half)))) {
            refine(frames[focus.region],focus.local,radius);
            if (detail_ && patch_.region==focus.region && patch_.radius<radius*8.) {
                const auto at=middle+patch_.centre;
                dl->AddImage(detail_->id(),xy(screen(at-patch_.radius)),xy(screen(at+patch_.radius)));
            }
        }
        for (const auto at:police.units) {
            const auto p=screen(at);
            if (glm::all(glm::greaterThanEqual(p,Point(0))) && glm::all(glm::lessThan(p,size)))
                mapkey::police(dl,xy(p));
        }
        const auto playerAt=screen(player);
        if (glm::all(glm::greaterThanEqual(playerAt,Point(0))) && glm::all(glm::lessThan(playerAt,size)))
            hud::arrow(dl,xy(playerAt),facing,11.f,IM_COL32_WHITE);
        const auto icon=[&](Point at) {
            const auto a=screen(at);
            if (a.x<0 || a.y<0 || a.x>size.x || a.y>size.y) return;
            const auto tri=[&](double r,ImU32 c) {
                dl->AddTriangleFilled(xy(a+Point(0,-r)),xy(a+Point(r,r*.78)),xy(a+Point(-r,r*.78)),c);
            };
            tri(6.7,IM_COL32(18,30,43,228));
            tri(4.7,IM_COL32(255,227,33,255));
        };
        if (frame.streaming) airports(frame,camera,size,dl);
        else if (hubs) {
            if (fit) for (const auto& f:frames) icon(f.origin-frame.origin);
            else for (int y=-2;y<=2;++y) for (int x=-3;x<=3;++x) icon(middle+Point(x,y)*town::kChartSpan);
        }
        const auto px=glm::clamp(float(size.y*.021),13.f,19.f);
        const char* message=findingStreets ? "Drawing streets" :
            "Wheel zoom    Drag pan    Right click travel    G local    M close";
        const auto pos=ImVec2(22.f,float(size.y)-px-22.f);
        dl->AddText(ImGui::GetFont(),px,{pos.x+1,pos.y+1},IM_COL32(8,21,35,255),message);
        dl->AddText(ImGui::GetFont(),px,pos,IM_COL32(225,237,239,255),message);
        if (clicked) {
            auto hit=camera.pick(frame,size,cursor);
            if (hit) hit->local=town::mapDestination(hit->local,frames[hit->region].bounds);
            return hit;
        }
        return {};
    }
};
