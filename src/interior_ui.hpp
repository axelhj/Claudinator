#pragma once

#include "play.hpp"

#include <SDL3/SDL.h>
#include <imgui.h>

class LiftPanel {
public:
    bool open() const { return open_; }
    bool show(const Play& play) {
        if (!play.atLift()) return false;
        open_ = true;
        floor_ = 0;
        return true;
    }

    bool key(Play& play, SDL_Keycode key) {
        if (!open_) return false;
        if (key == SDLK_ESCAPE || key == SDLK_F) open_ = false;
        else if (key == SDLK_RETURN || key == SDLK_KP_ENTER) {
            if (play.takeLift(floor_ - 1)) open_ = false;
        } else if (key == SDLK_BACKSPACE) floor_ /= 10;
        else if (key >= SDLK_0 && key <= SDLK_9)
            floor_ = floor_ < 10 ? floor_ * 10 + int(key - SDLK_0) : int(key - SDLK_0);
        return true;
    }

    void draw(const Play& play) {
        if (!play.atLift()) {
            open_ = false;
            return;
        }
        const ImVec2 screen = ImGui::GetIO().DisplaySize;
        const ImVec2 at(screen.x * .5f, screen.y * .78f);
        ImGui::SetNextWindowPos(at, ImGuiCond_Always, {.5f, .5f});
        constexpr auto flags = ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs;
        if (ImGui::Begin("##Lift", nullptr, flags)) {
            if (open_) {
                int top = int(play.interior()->floors.size());
                ImGui::Text("Elevator   Floors 1–%d", top);
                const auto& p=*play.interior();
                const bool missing=floor_>0 && floor_<=top && fire::slabGone(p.breaches,p.floors[floor_-1].base);
                if (floor_ > 0) ImGui::Text("Destination %d%s", floor_, floor_ > top || missing ? "  (unavailable)" : "");
                else ImGui::TextUnformatted("Enter a floor number");
                ImGui::TextUnformatted("Enter travel   Esc close");
            } else ImGui::TextUnformatted("F   Elevator");
        }
        ImGui::End();
    }

private:
    bool open_ = false;
    int floor_ = 0;
};
