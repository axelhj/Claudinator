#pragma once

#include "armoury_preview.hpp"
#include "armoury_stock.hpp"
#include "play.hpp"

#include <SDL3/SDL_keycode.h>
#include <imgui.h>

class ArmouryMenu {
    bool open_=false;
    int row_=0;
    double purchasedUntil_=0;
    weapons::shop::Preview preview_;

    void buy(Play& play) {
        if (play.buyWeapon(weapons::shop::stock[row_])) purchasedUntil_=ImGui::GetTime()+1.9;
        open_=false;
    }

    void drawModel(weapons::Id id,float width) {
        const auto corner=ImGui::GetCursorScreenPos();
        auto* list=ImGui::GetWindowDrawList();
        const auto screen=[&](glm::vec2 p) {
            return ImVec2(corner.x+(.50f+.5f*p.x)*width,corner.y+(.25f+.5f*p.y)*width);
        };
        list->AddRectFilled(corner,screen({1,.5f}),IM_COL32(29,43,43,255),5.f);
        const auto flags=list->Flags;
        list->Flags&=~ImDrawListFlags_AntiAliasedFill;
        for (const auto& t:preview_.project(id,float(ImGui::GetTime()))) {
            const auto ink=ImGui::ColorConvertFloat4ToU32({t.colour.x,t.colour.y,t.colour.z,1.f});
            list->AddTriangleFilled(screen(t.points[0]),screen(t.points[2]),screen(t.points[1]),ink);
        }
        list->Flags=flags;
        ImGui::Dummy({width,width*.5f});
    }

public:
    bool open() const { return open_; }
    bool show(const Play& play) {
        if (!play.inArmoury(true)) return false;
        const auto& inv=play.inventory();
        for (int i=0;i<weapons::shop::count;++i) {
            row_=i;
            if (!inv.owns(weapons::shop::stock[i])) break;
            if (i==weapons::shop::count-1) row_=0;
        }
        open_=true;
        return true;
    }

    bool key(Play& play,SDL_Keycode key,bool repeat) {
        if (!open_) return false;
        constexpr int count=weapons::shop::count;
        if (key==SDLK_UP || key==SDLK_LEFT) row_=(row_+count-1)%count;
        else if (key==SDLK_DOWN || key==SDLK_RIGHT) row_=(row_+1)%count;
        else if (!repeat) {
            if (key==SDLK_ESCAPE) open_=false;
            else if (key==SDLK_RETURN || key==SDLK_KP_ENTER || key==SDLK_F) buy(play);
            else if (key>=SDLK_1 && key<=SDLK_9) { row_=int(key-SDLK_1); buy(play); }
            else if (key>=SDLK_KP_1 && key<=SDLK_KP_9) { row_=int(key-SDLK_KP_1); buy(play); }
        }
        return true;
    }

    void draw(Play& play) {
        if (!play.inArmoury(true)) { open_=false; return; }
        const auto display=ImGui::GetIO().DisplaySize;
        const float width=std::min(display.x*.88f,display.y*.54f);
        const auto at=open_ ? ImVec2(display.x*.77f,display.y*.50f) : ImVec2(display.x*.5f,display.y*.82f);
        ImGui::SetNextWindowPos({std::min(at.x,display.x-width*.5f-18.f),at.y},ImGuiCond_Always,{.5f,.5f});
        constexpr auto flags=ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoDecoration |
                             ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing;
        const ImVec4 gold(1.f,.78f,.36f,1.f),sage(.48f,.85f,.74f,1.f);
        const auto& inv=play.inventory();
        if (ImGui::Begin("Gun shop",nullptr,flags)) {
            if (!open_) {
                if (ImGui::GetTime()<purchasedUntil_)
                    ImGui::TextColored(sage,"Purchased   %s",weapons::spec(weapons::shop::stock[row_]).name);
                else ImGui::TextUnformatted("F   Gun shop");
            } else {
                ImGui::TextColored(gold,"GUN SHOP");
                ImGui::Separator();
                const auto chosen=weapons::shop::stock[row_];
                drawModel(chosen,width);
                ImGui::Text("%s     %d ammo",weapons::spec(chosen).name,weapons::spec(chosen).pickupAmmo);
                ImGui::Separator();
                for (int i=0;i<weapons::shop::count;++i) {
                    const auto id=weapons::shop::stock[i];
                    const auto ink=i==row_ ? gold : ImGui::GetStyleColorVec4(ImGuiCol_Text);
                    ImGui::TextColored(ink,"%d    %s",i+1,weapons::spec(id).name);
                    if (inv.owns(id)) {
                        ImGui::SameLine(width*.71f);
                        ImGui::TextColored(sage,"%s",inv.ammo(id)<weapons::spec(id).pickupAmmo ? "Refill" : "Owned");
                    }
                }
                ImGui::Separator();
                ImGui::TextUnformatted("1-9   Buy      Arrows   Preview");
                ImGui::TextUnformatted("F   Buy selected      Esc   Close");
            }
        }
        ImGui::End();
    }
};
