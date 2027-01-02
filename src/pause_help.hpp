#pragma once

#include "report_marker.hpp"

#include <algorithm>
#include <imgui.h>

namespace help {

inline void heading(const char* label) {
    ImGui::Spacing();
    ImGui::TextColored({.54f,.81f,1.f,1.f},"%s",label);
    ImGui::Separator();
}

inline void control(const char* binding,const char* action) {
    const float keys=std::min(ImGui::GetFontSize()*10.f,ImGui::GetContentRegionAvail().x*.4f);
    ImGui::TextColored({.85f,.88f,.94f,1.f},"%s",binding);
    if (ImGui::CalcTextSize(binding).x+8.f<keys) ImGui::SameLine(keys);
    ImGui::TextWrapped("%s",action);
}

inline void controls() {
    heading("On foot");
    control("W A S D","Move or swim");
    control("Shift / Ctrl","Sprint or swim faster / walk");
    control("Space","Jump");
    control("F","Interact, board, exit or take a job");
    control("Shift+F","Take over a boat");
    control("E","Draw or holster");
    control("1","Cycle flares, knife and bare hands");
    control("2 / 3 / 4","Pistols / automatics and shotguns / heavy weapons");
    control("Right / left mouse","Aim / fire");
    control("Backspace","Abandon the current job");

    heading("Driving and riding");
    control("W / S","Accelerate / brake or reverse");
    control("A / D","Steer");
    control("Space","Handbrake or bike rear brake");
    control("Arrows","Lean on a motorcycle");
    control("Up / Down","Raise / lower the wheel loader bucket");
    control("I","Right an overturned car");
    control("F2","Respawn in your last vehicle here");
    control("F3","Return your current vehicle to the last safe stretch of road");

    heading("Aircraft");
    control("W / S","Power or helicopter collective");
    control("Arrows","Pitch and roll");
    control("A / D","Rudder or helicopter yaw");
    control("Q / H","Landing gear / flight hold");
    control("Space","Air brake");
    control("Left mouse / Z","Fire the machine gun on any armed aircraft, including the bomber.");
    control("Right mouse / X","Launch a missile from a fighter or attack helicopter.");
    control("C","Drop bombs from a fighter or bomber. Hold C for repeated drops in the bomber. "
                "In an attack helicopter, fire incendiary missiles.");
    control("F","Eject or jump. Press again to deploy your parachute (unavailable on airliners).");

    heading("Map and travel");
    control("M / G","Map / toggle world view");
    control("Drag / wheel","Pan / zoom");
    control("Left / right click","Place a pin / travel here");
    control("C / Shift+C","Cities / overseas cities");
    control("A / J / Shift+A","Civilian airfields / jet airports / military bases");
    control("H / R / S / Q","Harbours / stations / showrooms / quarries");
    control("P / Shift+P","Nearby mountain passes / highest passes");
    control("I","Cycle through archipelagos, starting with local islands");
    control("Esc","Cancel a journey while loading");

    heading("Camera and replay");
    control("5 - 8","Change camera");
    control("R","Start or leave replay");
    control("W A S D / arrows","Move the replay camera");
    control("E / Q","Raise / lower the camera");
    control("Mouse / wheel","Look around / zoom");
    control("Space / [ ]","Pause replay / seek one second");

    heading("World");
    control("O / P","Cycle season / weather");
    control("I / L","Change time of day / show coordinates");
    control("Tab","Switch between play and free flight");
    control("F9 / + -","Road demo / adjust demo speed");
}

inline void legend(ImU32 colour,const char* label) {
    auto p=ImGui::GetCursorScreenPos();
    const float px=ImGui::GetTextLineHeight();
    hud::plus(ImGui::GetWindowDrawList(),{p.x+px*.5f,p.y+px*.5f},px,colour);
    ImGui::Dummy({px,px});
    ImGui::SameLine();
    ImGui::TextWrapped("%s",label);
}

inline void policeGuide() {
    heading("Police and wanted levels");
    legend(hud::kWitness,"Yellow   A witness report is pending");
    legend(hud::kAlert,"Red       Police have received a report");
    ImGui::Spacing();
    ImGui::TextWrapped("A witness takes three minutes to report damage, injuries or a disturbance. "
                       "The call goes through if the witness is still able to make it. "
                       "Attacking police or damaging their property alerts them immediately.");

    heading("Where are they looking?");
    ImGui::TextWrapped("The top right shows your wanted level and the search radius around the "
                       "last reported incident. The centre stays there when you move. "
                       "More serious damage widens the search and raises your level.");
    ImGui::Spacing();
    ImGui::TextWrapped("A patrol within 100 m can spot you in the search area. "
                       "An asterisk means a unit is tracking you. Look for flashing blue blips on the map. "
                       "Higher levels can bring helicopters and a SCRAM van.");

    heading("Losing a pursuit");
    ImGui::TextWrapped("Get more than 1 km from a pursuing unit to shake it. "
                       "The report stays active, so another patrol can spot you again.");
    ImGui::Spacing();
    ImGui::TextWrapped("The radius shrinks as reports age. Your level can fall too. "
                       "Each report expires after 20 minutes of play. Being subdued clears your wanted status.");
}

struct Page {
    bool open=false,article=false;
    void show() { open=true; article=false; }
    void draw(ImVec2 screen) {
        const float unit=ImGui::GetFontSize();
        const float width=std::min(screen.x-24.f,72.f*unit);
        const float height=std::min(screen.y-24.f,42.f*unit);
        ImGui::SetNextWindowSize({width,height});
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,{16.f,14.f});
        const auto flags=ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoMove;
        if (ImGui::Begin("Help",nullptr,flags)) {
            const bool wide=width>=unit*60.f;
            if (ImGui::Button("Back  Esc",{unit*7.f,unit*1.9f})) open=false;
            ImGui::SameLine();
            if (wide) {
                ImGui::AlignTextToFramePadding();
                ImGui::TextUnformatted("Help");
                ImGui::SameLine(0,unit);
                ImGui::TextDisabled("Scroll for more controls");
            } else {
                if (ImGui::Button("Controls")) article=false;
                ImGui::SameLine();
                if (ImGui::Button("Police")) article=true;
            }
            ImGui::Separator();
            if (wide || !article) {
                const float w=wide ? ImGui::GetContentRegionAvail().x*.51f : 0.f;
                if (ImGui::BeginChild("Controls",{w,0})) controls();
                ImGui::EndChild();
            }
            if (wide || article) {
                if (wide) ImGui::SameLine(0,unit*1.5f);
                if (ImGui::BeginChild("Wanted",{0,0})) policeGuide();
                ImGui::EndChild();
            }
        }
        ImGui::End();
        ImGui::PopStyleVar();
    }
};

}
