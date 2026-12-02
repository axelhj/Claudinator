// The ticket machine's numbered destination list. A selection identifies a region and an
// in-region station; a negative station means the destination region's main station.
#pragma once

#include "plan.hpp"

#include <SDL3/SDL_keycode.h>
#include <imgui.h>

#include <algorithm>
#include <optional>
#include <vector>

struct TicketDestination {
    unsigned region;
    int station;
};

class TicketMenu {
public:
    bool open() const { return open_; }

    void show(const town::Plan& plan) {
        destinations_.clear();
        for (std::size_t i = 0; i < plan.railway().stations.size(); ++i)
            destinations_.push_back({plan.frame().id, int(i)});
        megacityStation_ = -1;
        if (!plan.metro().metros().empty()) {
            double best = 1e18;
            for (std::size_t i = 0; i < plan.railway().stations.size(); ++i) {
                const auto p = plan.railway().at(plan.railway().stations[i].s);
                const double distance = glm::distance(p, plan.metro().metros().front().centre);
                if (distance < best) best = distance, megacityStation_ = int(i);
            }
        }
        page_ = 0;
        open_ = true;
        unavailable_ = false;
    }

    std::optional<TicketDestination> key(SDL_Keycode key) {
        if (key == SDLK_ESCAPE) open_ = false;
        if (key == SDLK_LEFT && page_ > 0) --page_;
        if (key == SDLK_RIGHT && (page_ + 1) * kPerPage < destinations_.size()) ++page_;
        int number = -1;
        if (key >= SDLK_1 && key <= SDLK_9) number = int(key - SDLK_1);
        if (key >= SDLK_KP_1 && key <= SDLK_KP_9) number = int(key - SDLK_KP_1);
        if (number < 0) return std::nullopt;
        const std::size_t i = page_ * kPerPage + std::size_t(number);
        if (i >= destinations_.size()) return std::nullopt;
        open_ = false;
        return destinations_[i];
    }

    void unavailable() { open_ = true, unavailable_ = true; }

    void draw(bool nearMachine, int mainStation) const {
        if (!open_ && !nearMachine) return;
        const ImVec2 display = ImGui::GetIO().DisplaySize;
        ImGui::SetNextWindowPos({display.x * (open_ ? 0.76f : 0.5f), display.y * (open_ ? 0.52f : 0.82f)}, ImGuiCond_Always, {0.5f, 0.5f});
        constexpr ImGuiWindowFlags flags = ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoDecoration |
                                           ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing;
        if (ImGui::Begin("Ticket machine", nullptr, flags)) {
            if (!open_) {
                ImGui::TextUnformatted("E   Ticket machine");
            } else {
                ImGui::TextUnformatted("Choose a destination");
                ImGui::Separator();
                const std::size_t start = page_ * kPerPage, end = std::min(start + kPerPage, destinations_.size());
                for (std::size_t i = start; i < end; ++i) {
                    const auto& d = destinations_[i];
                    const int key = int(i - start) + 1;
                    ImGui::Text("%d   Station %d%s", key, d.station + 1,
                                d.station == megacityStation_ ? " (nearest megacity)"
                                : d.station == mainStation ? " (central)" : "");
                }
                if (unavailable_) ImGui::TextUnformatted("No platform is available at that destination.");
                ImGui::Separator();
                if (destinations_.size() > kPerPage) ImGui::Text("Left / Right   Page %zu of %zu", page_ + 1, (destinations_.size() + kPerPage - 1) / kPerPage);
                ImGui::TextUnformatted("Esc   Close");
            }
        }
        ImGui::End();
    }

private:
    int megacityStation_ = -1;
    static constexpr std::size_t kPerPage = 9;
    std::vector<TicketDestination> destinations_;
    std::size_t page_ = 0;
    bool open_ = false, unavailable_ = false;
};
