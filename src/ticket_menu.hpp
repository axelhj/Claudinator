#pragma once

#include "air_travel.hpp"
#include "ticket_destination.hpp"
#include <SDL3/SDL_keycode.h>
#include <imgui.h>

class TicketMenu {
public:
    bool open() const { return open_; }

    void show(const town::Plan& plan,bool air=false,glm::dvec3 feet={}) {
        main_.clear();
        branches_.clear();
        airport_=air;
        origin_=air ? town::travel::StationMachine{} : town::travel::machine(plan,feet);
        local_=false;
        const unsigned region=plan.frame().id;
        if (air) {
            for (unsigned i=0;i<town::kRegionCount;++i) {
                std::string label="Airport "+std::to_string(i+1);
                if (!i) label+="   Home";
                if (i==town::kDesertRegion) label+="   Desert";
                if (i==town::kJungleRegion) label+="   Jungle";
                if (i==region) label+="   (this region)";
                main_.push_back({{i,0,true,true},std::move(label)});
            }
            const auto hubs=town::travel::gateways(plan);
            const int first=TicketDestination{region,0,true,true}.local(plan.frame()) ? 1 : 0;
            for (int i=first;i<int(hubs.size());++i) {
                std::string label="Airport "+std::to_string(region+1)+"."+std::to_string(i+1);
                label+=hubs[i]->widebodyAirport() ? "   Widebody" : "   Regional";
                main_.push_back({{region,i,true},std::move(label)});
            }
        } else {
            const auto& rail=plan.railway();
            int metro=-1;
            double best=1.e18;
            if (!plan.metro().metros().empty()) for (int i=0;i<int(rail.stations.size());++i) {
                const auto p=rail.at(rail.stations[i].s);
                const double distance=glm::distance(p,plan.metro().metros().front().centre);
                if (distance<best) best=distance,metro=i;
            }
            const int central=rail.mainStation(plan.towns());
            for (int i=0;i<int(rail.stations.size());++i) {
                auto label="Station "+std::to_string(i+1);
                if (i==metro) label+="   Megacity";
                else if (i==central) label+="   Central";
                main_.push_back({{region,i},std::move(label)});
            }
            for (const auto& stop:plan.localRail().stations) {
                const int n=int(branches_.size());
                auto label="Line "+std::to_string(stop.line+1)+"   Stop "+std::to_string(n+1);
                if (stop.express>=0) label+="   Express "+std::to_string(stop.express+1);
                else if (stop.interchange) label+="   Junction";
                branches_.push_back({{region,int(rail.stations.size())+n},std::move(label),stop.line==origin_.line});
            }
            local_=origin_.local() || main_.empty();
        }
        page_=originPage();
        open_=true;
        unavailable_=false;
    }

    std::optional<TicketDestination> key(SDL_Keycode key) {
        if (key==SDLK_ESCAPE) open_=false;
        if (key==SDLK_TAB && switchable()) { local_=!local_; page_=originPage(); }
        if (key==SDLK_LEFT && page_) --page_;
        if (key==SDLK_RIGHT && (page_+1)*kPerPage<list().size()) ++page_;
        int number=-1;
        if (key>=SDLK_1 && key<=SDLK_9) number=int(key-SDLK_1);
        if (key>=SDLK_KP_1 && key<=SDLK_KP_9) number=int(key-SDLK_KP_1);
        if (number<0) return {};
        const auto i=page_*kPerPage+std::size_t(number);
        if (i>=list().size()) return {};
        open_=false;
        return list()[i].destination;
    }

    void unavailable() { open_=true; unavailable_=true; }

    void draw(bool nearMachine,bool nearAirport) const {
        if (!open_ && !nearMachine && !nearAirport) return;
        const auto display=ImGui::GetIO().DisplaySize;
        ImGui::SetNextWindowPos({display.x*(open_?.76f:.5f),display.y*(open_?.52f:.82f)},ImGuiCond_Always,{.5f,.5f});
        constexpr auto flags=ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoDecoration |
                             ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing;
        if (ImGui::Begin("Ticket machine",nullptr,flags)) {
            if (!open_) ImGui::TextUnformatted(nearAirport ? "F   Airport tickets" : "F   Ticket machine");
            else {
                if (local_ && origin_.local()) ImGui::Text("Local trains     Line %d",origin_.line+1);
                else ImGui::TextUnformatted(airport_ ? "Departures" : local_ ? "Local trains" : "High-speed trains");
                ImGui::Separator();
                const auto start=page_*kPerPage;
                for (auto i=start;i<std::min(start+kPerPage,list().size());++i) {
                    const auto& row=list()[i];
                    const bool here=local_==origin_.local() && origin_.station==int(i);
                    const auto ink=here ? ImVec4(1.f,.82f,.35f,1.f) :
                        row.onLine ? ImVec4(.47f,.9f,.93f,1.f) : ImGui::GetStyleColorVec4(ImGuiCol_Text);
                    ImGui::TextColored(ink,"%d    %s%s",int(i-start)+1,row.label.c_str(),here ? "    You are here" : "");
                }
                if (unavailable_) ImGui::TextUnformatted("Destination unavailable.");
                ImGui::Separator();
                if (switchable()) ImGui::TextUnformatted(local_ ? "Tab   High-speed" : "Tab   Local");
                if (list().size()>kPerPage)
                    ImGui::Text("Left / Right   Page %zu of %zu",page_+1,(list().size()+kPerPage-1)/kPerPage);
                ImGui::TextUnformatted("Esc   Close");
            }
        }
        ImGui::End();
    }

private:
    struct Row { TicketDestination destination; std::string label; bool onLine=false; };
    town::travel::StationMachine origin_;
    std::size_t originPage() const {
        return local_ && origin_.local() ? std::size_t(origin_.station)/kPerPage : 0;
    }
    static constexpr std::size_t kPerPage=9;
    std::vector<Row> main_,branches_;
    const std::vector<Row>& list() const { return local_ ? branches_ : main_; }
    bool switchable() const { return !main_.empty() && !branches_.empty(); }
    std::size_t page_=0;
    bool open_=false,unavailable_=false,airport_=false,local_=false;
};
