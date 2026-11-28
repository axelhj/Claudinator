// The start menu (ImGui, app only): a crude screen over the town. New game (with the seed typed
// in, or a random one), resume a game in progress, quit. Esc in the game opens it again; Esc in
// the menu resumes. --no-menu (and scripted runs) never show it.
#pragma once

#include "rng.hpp"

#include "trophy_draw.hpp"

#include <imgui.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>

enum class MenuAction { None, NewGame, Resume, Quit };

struct Menu {
    bool open = false;
    bool inGame = false;   // a game is running (Resume shown)
    bool trophy = false;   // this seed's missions are all passed (the cup shows)
    char seedText[16] = "42";

    void setSeed(std::uint32_t seed) { std::snprintf(seedText, sizeof seedText, "%u", unsigned(seed)); }
    // Typed digits past 32 bits clamp to the largest seed.
    std::uint32_t seed() const {
        const unsigned long long v = std::strtoull(seedText, nullptr, 10);
        return v > 0xFFFFFFFFull ? 0xFFFFFFFFu : std::uint32_t(v);
    }

    // Draws the menu if open; `ticks` (any changing number) seeds the random button.
    MenuAction draw(std::uint64_t ticks) {
        if (!open) return MenuAction::None;
        const ImGuiIO& io = ImGui::GetIO();
        ImGui::GetBackgroundDrawList()->AddRectFilled({0, 0}, io.DisplaySize, IM_COL32(10, 14, 20, 140));
        ImGui::SetNextWindowPos({io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f}, ImGuiCond_Always, {0.5f, 0.5f});
        ImGui::SetNextWindowSize({320, 0});
        const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings |
                                       ImGuiWindowFlags_NoMove | ImGuiWindowFlags_AlwaysAutoResize;
        MenuAction action = MenuAction::None;
        if (ImGui::Begin("menu", nullptr, flags)) {
            ImGui::SetWindowFontScale(1.6f);
            ImGui::TextUnformatted("town");
            ImGui::SetWindowFontScale(1.0f);
            ImGui::TextDisabled("a procedural coastal town");
            if (trophy) {  // the cup, top right of the window
                const ImVec2 w = ImGui::GetWindowPos();
                hud::cup(ImGui::GetWindowDrawList(), {w.x + ImGui::GetWindowWidth() - 40.0f, w.y + 62.0f}, 50.0f);
            }
            ImGui::Separator();
            const ImVec2 wide(-1.0f, 34.0f);
            if (inGame && ImGui::Button("Resume", wide)) action = MenuAction::Resume;
            ImGui::TextUnformatted("Seed");
            ImGui::SetNextItemWidth(200.0f);
            ImGui::InputText("##seed", seedText, sizeof seedText, ImGuiInputTextFlags_CharsDecimal);
            ImGui::SameLine();
            if (ImGui::Button("Random")) setSeed(std::uint32_t(rng::hash(ticks, 0x5EED) % 1000000u));
            if (ImGui::Button(inGame ? "New game" : "Start", wide)) action = MenuAction::NewGame;
            if (ImGui::Button("Quit", wide)) action = MenuAction::Quit;
            ImGui::TextDisabled("Esc: menu   Tab: walk / fly");
        }
        ImGui::End();
        return action;
    }
};
