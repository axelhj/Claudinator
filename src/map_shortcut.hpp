#pragma once

#include "map_index.hpp"

#include <imgui.h>

#include <deque>

// A jump requested during a region change must wait for that region's
// landmark index. Keep the modifier from the original keypress.
class MapShortcut {
    struct Press { ImGuiKey key; bool shift; };
    std::deque<Press> keys_;
    unsigned islandPresses_=0;
public:
    // The local map and world atlas share this cycle. Resolve the key on
    // the active plan before choosing which surface draws the new camera.
    bool islands(town::PendingMapIndex& index,glm::dvec2& centre,double& mpp,glm::dvec2 size) {
        if (ImGui::IsKeyPressed(ImGuiKey_I,false)) ++islandPresses_;
        auto& groups=index.poll().places.archipelagos;
        if (!index.ready()) return false;
        while (islandPresses_) {
            --islandPresses_;
            if (const auto* group=groups.cycle()) {
                centre=group->centre();
                mpp=group->scale(size);
            }
        }
        return !groups.empty();
    }

    void apply(const town::Plan& plan,town::PendingMapIndex& index,glm::dvec2 player,glm::dvec2& centre,
               double& mpp,float height) {
        for (auto key:{ImGuiKey_Q,ImGuiKey_P,ImGuiKey_S,ImGuiKey_H,ImGuiKey_R,ImGuiKey_O,ImGuiKey_J,ImGuiKey_A,ImGuiKey_C})
            if (ImGui::IsKeyPressed(key,false)) keys_.push_back({key,ImGui::GetIO().KeyShift});
        auto& places=index.poll().places;
        if (!index.ready()) return;
        const auto frame=[&](glm::dvec2 p,double metres){centre=p;mpp=metres/height;};
        const auto& harbours=plan.harbours();
        for (auto [key,shift]:keys_) {
            if (key==ImGuiKey_Q) {
                if (const auto* q=places.quarries.cycle(player))
                    frame(town::MapQuarries::focus(*q),q->reach()*2.75);
            }
            if (key==ImGuiKey_P) {
                if (const auto* pass=places.passes.cycle(player,shift))
                    frame(pass->at,std::max(620.,2.55*pass->radius));
            }
            if (key==ImGuiKey_S && places.showrooms)
                frame(plan.showrooms()[places.nextShowroom++%places.showrooms].gate(),480.);
            if (key==ImGuiKey_H && !harbours.empty())
                frame(harbours[places.nextHarbour++%harbours.size()].gate(),1600.);
            if (key==ImGuiKey_R && !places.railStops.empty())
                frame(places.railStops[places.nextRail++%places.railStops.size()],400.);
            if (key==ImGuiKey_O && !places.oases.empty())
                frame(places.oases[places.nextOasis++%places.oases.size()],620.);
            if (key==ImGuiKey_J || key==ImGuiKey_A) {
                if (const auto id=places.cycleAirfield(shift,key==ImGuiKey_J)) {
                    const auto& field=plan.airfields()[*id];
                    frame(field.gate(),std::max(1600.,field.length*1.15));
                }
            }
            if (key==ImGuiKey_C) {
                if (const auto city=places.cycleCity(shift)) frame(city->centre,city->radius*(shift ? 5.2 : 2.2));
            }
        }
        keys_.clear();
    }
};
