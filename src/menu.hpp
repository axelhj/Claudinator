                                                                                                
                                                                                                
                                                                 
#pragma once

#include "rng.hpp"
#include "pause_help.hpp"

#include "trophy_draw.hpp"

#include <imgui.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <string_view>

enum class MenuAction { None, NewGame, Resume, Demo, Quit };

struct Menu {
    std::uint64_t totalDamage=0, spawnDamage=0;
    int trafficPercent=100;
    bool touring=false;
    help::Page guide;
    bool open = false;
    bool inGame = false;                                      
    bool trophy = false;                                                         
    char seedText[16] = "42";

    void setSeed(std::uint32_t seed) { std::snprintf(seedText, sizeof seedText, "%u", unsigned(seed)); }
                                                           
    std::uint32_t seed() const {
        const unsigned long long v = std::strtoull(seedText, nullptr, 10);
        return v > 0xFFFFFFFFull ? 0xFFFFFFFFu : std::uint32_t(v);
    }

                                                                                     
    static void loss(const char* label,std::uint64_t value) {
        auto money=std::to_string(value);
        for (int i=int(money.size())-3;i>0;i-=3) money.insert(i,1,',');
        money.insert(0,1,'$');
        ImGui::TextDisabled("%s",label);
        ImGui::SameLine(ImGui::GetWindowWidth()-ImGui::CalcTextSize(money.c_str()).x-10.f);
        ImGui::TextUnformatted(money.c_str());
    }

    void escape(bool repeat) {
        if (repeat) return;
        if (open && guide.open) guide.open=false;
        else open=!(open && inGame);
    }

    void capture(std::string_view act,float elapsed,bool shot) {
        if (!shot || elapsed<=1.5f) return;
        if (act=="pause" || act=="damages" || act=="help") open=inGame=true;
        if (act=="help") guide.show();
    }

    MenuAction draw(std::uint64_t ticks) {
        if (!open) return MenuAction::None;
        const ImGuiIO& io = ImGui::GetIO();
        ImGui::GetBackgroundDrawList()->AddRectFilled({0, 0}, io.DisplaySize, IM_COL32(10, 14, 20, 140));
        ImGui::SetNextWindowPos({io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f}, ImGuiCond_Always, {0.5f, 0.5f});
        if (inGame && guide.open) {
            guide.draw(io.DisplaySize);
            return MenuAction::None;
        }
        ImGui::SetNextWindowSize({356, 0});
        const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings |
                                       ImGuiWindowFlags_NoMove | ImGuiWindowFlags_AlwaysAutoResize;
        MenuAction action = MenuAction::None;
        if (ImGui::Begin("menu", nullptr, flags)) {
            ImGui::SetWindowFontScale(1.6f);
            ImGui::TextUnformatted("town");
            ImGui::SetWindowFontScale(1.0f);
            ImGui::TextDisabled("a procedural coastal town");
            if (trophy) {                                     
                const ImVec2 w = ImGui::GetWindowPos();
                hud::cup(ImGui::GetWindowDrawList(), {w.x + ImGui::GetWindowWidth() - 40.0f, w.y + 62.0f}, 50.0f);
            }
            ImGui::Separator();
            const ImVec2 wide(-1.0f, 34.0f);
            if (inGame) {
                if (ImGui::Button("Resume",wide)) action=MenuAction::Resume;
                if (ImGui::Button("Help",wide)) guide.show();
                ImGui::Spacing();
                ImGui::TextUnformatted("Property damage");
                ImGui::SetWindowFontScale(.8f);
                loss("This life",spawnDamage);
                loss("All time",totalDamage);
                ImGui::SetWindowFontScale(1.f);
                ImGui::Separator();
                ImGui::TextUnformatted("Traffic density");
                ImGui::SameLine(ImGui::GetWindowWidth()-76.f);
                if (ImGui::SmallButton("Reset")) trafficPercent=100;
                ImGui::SetNextItemWidth(-1.f);
                ImGui::SliderInt("##traffic-density",&trafficPercent,2,600,"%d%%",ImGuiSliderFlags_AlwaysClamp);
                ImGui::Spacing();
                ImGui::Separator();
            }
            ImGui::TextUnformatted("Seed");
            ImGui::SetNextItemWidth(200.0f);
            ImGui::InputText("##seed", seedText, sizeof seedText, ImGuiInputTextFlags_CharsDecimal);
            ImGui::SameLine();
            if (ImGui::Button("Random")) setSeed(std::uint32_t(rng::hash(ticks, 0x5EED) % 1000000u));
            if (ImGui::Button(inGame ? "New game" : "Start", wide)) action = MenuAction::NewGame;
            if (touring) ImGui::TextDisabled("Road demo speed   + / -");
            if (ImGui::Button(touring?"Leave road demo  F9":"Road demo  F9",wide)) action=MenuAction::Demo;
            if (ImGui::Button("Quit", wide)) action = MenuAction::Quit;
            if (inGame) ImGui::TextDisabled("Esc   Resume     Tab   Walk / fly");
            else {
                ImGui::TextDisabled("Esc   Menu     Tab   Walk / fly");
                ImGui::TextDisabled("M     Map      O     Season");
                ImGui::TextDisabled("I     Day/night    P   Weather");
                ImGui::TextDisabled("F     Interact     E   Draw / holster");
                ImGui::TextDisabled("1-4   Weapons    1   Flares    R   Replay");
                ImGui::TextDisabled("F     Eject / jump (no chute on airliners)");
                ImGui::TextDisabled("LMB / Z   Machine gun on armed aircraft");
                ImGui::TextDisabled("RMB / X   Missile on fighter or attack heli");
                ImGui::TextDisabled("C   Bombs or incendiary missiles");
            }
        }
        ImGui::End();
        return action;
    }
};
