#pragma once

#include "map_survey_view.hpp"
#include "map_network.hpp"
#include "map_symbol_limits.hpp"
#include "map_places.hpp"
#include "map_legend.hpp"
#include "province_atlas.hpp"
#include "world_atlas.hpp"
#include "hud.hpp"

#include <chrono>
#include <future>
#include <utility>

// A low-resolution sheet remains visible while mountain relief and
// settlement surveys stream independently in the current viewport.
class MapAtlas {
    using Point=glm::dvec2;
    using Frame=town::RegionFrame;
    using Image=std::vector<std::uint8_t>;
    MapSurveyView terrain_;
    MapNetwork network_;
    std::future<Image> pending_;
    std::unique_ptr<MapTileImage> texture_;
    bool ready_=false;
    using Sheet=town::province::AtlasSheet;
    std::future<Sheet> locating_;
    Sheet requested_;
    std::stop_source stop_{std::nostopstate};
    std::shared_ptr<Sheet::Cache> markers_;
    std::shared_ptr<const town::province::Continent> continent_;
    std::optional<Sheet> air_;
    town::MapAbandonedFields abandoned_;
    std::vector<Point> barracks_;

    void settlements(const Frame& f,const town::atlas::Camera& view,Point size,ImDrawList* dl) {
        if (locating_.valid()) {
            if (locating_.wait_for(std::chrono::seconds(0))==std::future_status::ready) {
                auto result=locating_.get();
                if (!stop_.stop_requested()) air_=std::move(result);
            } else if (!requested_.relevant(view,size)) stop_.request_stop();
        }
        if (!air_ || !air_->covers(view,size)) {
            ready_=false;
            if (!locating_.valid()) {
                if (!markers_) markers_=std::make_shared<Sheet::Cache>();
                requested_=Sheet::viewport(view,size);
                stop_=std::stop_source{};
                locating_=std::async(std::launch::async,Sheet::make,f,view,size,continent_,markers_,stop_.get_token());
            }
            // Keep overlapping places visible while the next level loads.
            if (!air_) return;
        }
        const auto screen=[&](Point p){return size*.5+view.screen(p);};
        town::atlas::SymbolLayout layout(size,view.mpp);
        const double radius=std::clamp(4100./view.mpp,4.6,9.5);
        const auto mouse=ImGui::GetIO().MousePos;
        char info[96]{};
        const auto hover=[&](Point at,double r) {return glm::distance(at,Point(mouse.x,mouse.y))<r+2.;};
        const auto fields=[&](unsigned rank) {
            const bool large=rank>1;
            if (!large && view.mpp>2900.) return;
            for (auto it=air_->symbols.rbegin();it!=air_->symbols.rend();++it) {
                const auto& a=*it;
                if (a.rank!=rank) continue;
                const auto p=screen(a.position);
                const double r=large ? radius : radius*.73;
                if (!layout.reserve(p,r)) continue;
                if (rank==4) {
                    hud::militaryMarker(dl,xy(p),float(r));
                    if (hover(p,r)) std::snprintf(info,sizeof info,"Military airbase");
                    continue;
                }
                const auto colour=a.rank==3 ? mapkey::kWidebodyAirport : large ? mapkey::kLargeAirport : mapkey::kAirport;
                const auto mark=[&](double d,ImU32 fill) {
                    dl->AddTriangleFilled(xy(p+Point(0.,-d)),xy(p+Point(.86*d,.58*d)),xy(p+Point(-.86*d,.58*d)),fill);
                };
                mark(r+1.6,IM_COL32(6,23,37,220));
                mark(r,colour);
                if (hover(p,r)) std::snprintf(info,sizeof info,"%s",a.rank==3 ? "Widebody airport" :
                                                large ? "Jet airport" : "Airstrip");
            }
        };
        const auto towns=[&](bool major) {
            for (auto city:air_->cities) {
                if (city.population<950000 && major) break;
                if (city.population>=950000 && !major) continue;
                const double r=town::atlas::SymbolLayout::radius(city.population,view.mpp);
                if (!r) break;
                const auto p=screen(city.position);
                if (!layout.reserve(p,r)) continue;
                const bool metro=city.population>=60000;
                dl->AddCircleFilled(xy(p),float(r)+1.4f,IM_COL32(14,32,38,235));
                dl->AddCircleFilled(xy(p),float(r),metro ? mapkey::kCity : mapkey::kVillage);
                if (hover(p,r)) std::snprintf(info,sizeof info,"%s   Population %d",
                    metro ? "City" : city.population>=3000 ? "Town" : "Village",city.display);
            }
        };
        // At continental scale a large city and its airport can fall on
        // the same pixel. Share the space with a single order of priority.
        network_.mark(f,view,size,dl,layout);
        fields(4);
        towns(true);
        fields(3);
        towns(false);
        fields(2);
        fields(1);
        if (info[0]) {
            const auto extent=ImGui::CalcTextSize(info);
            const float x=std::max(2.f,std::min(mouse.x+14.f,float(size.x)-extent.x-20.f));
            const float y=std::max(2.f,mouse.y-extent.y-16.f);
            dl->AddRectFilled({x,y},{x+extent.x+16.f,y+extent.y+10.f},IM_COL32(10,22,32,224),4.f);
            dl->AddText({x+8.f,y+5.f},IM_COL32_WHITE,info);
        }
    }

    static void legend(ImDrawList* dl,Point size,double mpp,bool findingStreets,bool surveyed,bool full,bool islands) {
        const auto px=glm::clamp(float(size.y*.021),13.f,19.f);
        const auto baseline=float(size.y)-px-22.f;
        char message[128];
        if (findingStreets) std::snprintf(message,sizeof message,"Drawing streets");
        else std::snprintf(message,sizeof message,"Wheel zoom   Drag pan   Left pin   Right travel   %sG %s   M close",
                           islands ? "I archipelagos   " : "",full ? "return" : "world");
        const float width=ImGui::GetFont()->CalcTextSizeA(px,1.e6f,0.f,message).x;
        constexpr auto back=IM_COL32(9,24,36,207);
        constexpr auto ink=IM_COL32(232,243,246,255);
        dl->AddRectFilled({13.f,baseline-7.f},{31.f+width,baseline+px+7.f},back,5.f);
        dl->AddText(ImGui::GetFont(),px,{22.f,baseline},ink,message);
        const double desired=mpp*8.*px;
        const double power=std::pow(10.,std::floor(std::log10(desired)));
        const double metres=power*(desired>=power*5. ? 5. : desired>=power*2. ? 2. : 1.);
        const auto length=float(metres/mpp);
        char scale[40];
        std::snprintf(scale,sizeof scale,metres>=1000. ? "%.0f km" : "%.0f m",metres>=1000. ? metres/1000. : metres);
        const auto label=ImGui::GetFont()->CalcTextSizeA(px,1.e6f,0.f,scale).x;
        const float right=float(size.x)-22.f,left=right-length-label-11.f;
        if (left<width+52.f) return;
        dl->AddRectFilled({left-9.f,baseline-7.f},{right+9.f,baseline+px+7.f},back,5.f);
        const float y=baseline+.68f*px;
        dl->AddLine({left,y},{left+length,y},ink,2.f);
        for (float x:{left,left+length}) dl->AddLine({x,y-6.f},{x,y},ink,2.f);
        dl->AddText(ImGui::GetFont(),px,{right-label,baseline},ink,scale);
        if (!surveyed) return;
        const auto symbols=[&](bool draw) {
            float x=53.f+width;
            enum Icon { Airport, Dot, Mountain, Road, Rail };
            const auto key=[&](ImU32 colour,const char* text,Icon icon=Airport) {
                if (draw) {
                    const float r=px*.32f,cy=baseline+.55f*px;
                    if (icon==Airport) dl->AddTriangleFilled({x,cy-r},{x-r,cy+.6f*r},{x+r,cy+.6f*r},colour);
                    else if (icon==Mountain) mapkey::mountain(dl,{x,cy});
                    else if (icon==Road) dl->AddLine({x-r,cy},{x+r,cy},colour,2.f);
                    else if (icon==Rail) {
                        dl->AddLine({x-r,cy},{x+r,cy},IM_COL32(69,91,105,255),3.f);
                        for (float dx:{-r,.24f*r}) dl->AddLine({x+dx,cy},{x+dx+.76f*r,cy},colour,1.4f);
                    } else dl->AddCircleFilled({x,cy},r*.77f,colour);
                    dl->AddText(ImGui::GetFont(),px,{x+.68f*px,baseline},ink,text);
                }
                x+=ImGui::GetFont()->CalcTextSizeA(px,1.e6f,0.f,text).x+1.9f*px;
            };
            if (mpp>1550. && mpp*std::min(size.x,size.y)<town::kChartSpan*1.17 && !full) {
                key(mapkey::kPass,"Pass",Mountain);
                key(mapkey::kHighway,"Road",Road);
                key(IM_COL32(217,243,250,255),"Rail",Rail);
            }
            key(IM_COL32_BLACK,"Airbase");
            key(mapkey::kWidebodyAirport,"Widebody");
            key(mapkey::kLargeAirport,"Jet airport");
            if (mpp<=2900.) key(mapkey::kAirport,"Airstrip");
            if (mpp<=9200.) key(mapkey::kCity,"City",Dot);
            if (mpp<=1600.) key(mapkey::kVillage,"Town",Dot);
            return x-.6f*px;
        };
        if (const float end=symbols(false);end<left-18.f) {
            dl->AddRectFilled({39.f+width,baseline-7.f},{end,baseline+px+7.f},back,5.f);
            symbols(true);
        }
    }

    static ImVec2 xy(Point p) { return {float(p.x),float(p.y)}; }
    void request(const town::RegionCatalogue& frames) {
        if (texture_) return;
        if (!pending_.valid()) pending_=std::async(std::launch::async,town::atlas::coastlines,frames);
        if (pending_.wait_for(std::chrono::seconds(0))==std::future_status::ready)
            texture_=uploadMapTile(pending_.get(),town::atlas::sheet);
    }

public:
    ~MapAtlas() { cancelSurvey(); }
    void cancelSurvey() {
        if (locating_.valid()) stop_.request_stop();
        network_.cancel();
    }
    Point snap(const town::atlas::Camera& view,Point cursor) const {
        if (auto* pass=network_.under(view,view.at(cursor))) return view.screen(pass->at);
        return cursor;
    }
    bool ready() const { return ready_; }
    auto passes() const { return network_.marks(); }

    void include(const Frame& here,const town::Plan& plan) {
        network_.include(plan);
        for (const auto& post:plan.outposts()) {
            const auto at=post.centre+(plan.frame().origin-here.origin);
            if (std::find(barracks_.begin(),barracks_.end(),at)==barracks_.end()) barracks_.push_back(at);
        }
        abandoned_.include(town::abandoned::sites(plan),plan.frame().origin-here.origin);
    }

    void prefetch(const Frame& frame,std::shared_ptr<const town::province::Continent> continent={}) {
        continent_=std::move(continent);
        if (texture_ || pending_.valid()) return;
        auto frames=town::planet(frame.worldSeed);
        if (frame.streaming) for (auto& f:frames) f.streaming=true;
        pending_=std::async(std::launch::async,town::atlas::coastlines,std::move(frames));
    }

    bool preview(const Frame& frame,const town::atlas::Camera& view,Point size,ImDrawList* dl) {
        return terrain_.draw(frame,view,size,dl,true);
    }

    std::optional<town::Passage> draw(const Frame& frame,const town::atlas::Camera& camera,
                    Point player,glm::vec2 facing,Point size,bool overMap,bool findingStreets,town::MapPatrol police,
                    std::optional<Point> pin,std::span<const battle::Site> sites,bool islands) {
        auto frames=town::planet(frame.worldSeed);
        if (frame.streaming) for (auto& f:frames) f.streaming=true;
        request(frames);
        ready_=bool(texture_);
        auto* dl=ImGui::GetForegroundDrawList();
        const auto screen=[&](Point p){return size*.5+camera.screen(p);};
        const auto mouse=ImGui::GetIO().MousePos;
        const Point cursor=Point(mouse.x,mouse.y)-size*.5;
        const auto focus=town::locate(frame,camera.centre);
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
        if (!terrain_.draw(frame,camera,size,dl)) ready_=false;
        const auto icon=[&](Point at) {
            const auto a=screen(at);
            if (a.x<0 || a.y<0 || a.x>size.x || a.y>size.y) return;
            const auto tri=[&](double r,ImU32 c) {
                dl->AddTriangleFilled(xy(a+Point(0,-r)),xy(a+Point(r,r*.78)),xy(a+Point(-r,r*.78)),c);
            };
            tri(6.7,IM_COL32(18,30,43,228));
            tri(4.7,IM_COL32(255,227,33,255));
        };
        if (frame.streaming) {
            if (!network_.draw(frame,camera,size,dl,continent_,ready_ && !findingStreets)) ready_=false;
            settlements(frame,camera,size,dl);
        }
        else if (hubs) {
            if (fit) for (const auto& f:frames) icon(f.origin-frame.origin);
            else for (int y=-2;y<=2;++y) for (int x=-3;x<=3;++x) icon(middle+Point(x,y)*town::kChartSpan);
        }
        if (camera.mpp<=2900.) for (const auto at:abandoned_.dots) {
            const auto p=screen(town::atlas::nearest(at,camera.centre,fit));
            if (glm::all(glm::greaterThanEqual(p,Point(0))) && glm::all(glm::lessThan(p,size)))
                mapkey::abandonedField(dl,xy(p));
        }
        if (camera.mpp<=2900.) for (const auto at:barracks_) {
            const auto p=screen(town::atlas::nearest(at,camera.centre,fit));
            if (glm::all(glm::greaterThanEqual(p,Point(0))) && glm::all(glm::lessThan(p,size)))
                mapkey::barracks(dl,xy(p));
        }
        for (const auto& site:sites) {
            const auto p=screen(town::atlas::nearest(site.centre,camera.centre,fit));
            if (glm::any(glm::lessThan(p,Point(0))) || glm::any(glm::greaterThanEqual(p,size))) continue;
            const float radius=fit ? 5.f : 9.f;
            mapkey::battlefield(dl,xy(p),radius);
            if (clicked && glm::distance(p,Point(mouse.x,mouse.y))<=radius+1.)
                return town::Passage{frame.id,site.approach};
        }
        for (const auto at:police.units) {
            const auto p=screen(town::atlas::nearest(at,camera.centre,fit));
            if (glm::all(glm::greaterThanEqual(p,Point(0))) && glm::all(glm::lessThan(p,size)))
                mapkey::police(dl,xy(p));
        }
        if (pin) {
            const auto p=screen(*pin);
            if (glm::all(glm::greaterThanEqual(p,Point(0))) && glm::all(glm::lessThan(p,size)))
                hud::drawPin(dl,xy(p),1.f,mapkey::kPin);
        }
        const auto playerAt=screen(town::atlas::nearest(player,camera.centre,fit));
        if (glm::all(glm::greaterThanEqual(playerAt,Point(0))) && glm::all(glm::lessThan(playerAt,size)))
            hud::arrow(dl,xy(playerAt),facing,11.f,IM_COL32_WHITE);
        legend(dl,size,camera.mpp,findingStreets,frame.streaming,fit,islands);
        const auto* pass=overMap ? network_.under(camera,camera.at(cursor)) : nullptr;
        if (pass) mapkey::passLabel(dl,xy(screen(pass->at)),xy(playerAt),*pass);
        if (clicked) {
            auto hit=camera.pick(frame,size,snap(camera,cursor));
            if (hit) hit->local=town::mapDestination(hit->local,frames[hit->region].bounds);
            return hit;
        }
        return {};
    }
};
