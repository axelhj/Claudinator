#pragma once

#include "game.hpp"
#include "options.hpp"

inline void openScriptedMap(Game& game, const Options& opt, float acted) {
    if (opt.act != "map" || acted <= 1.0f || game.map.open()) return;
    const auto& metros = game.world.plan().metro().metros();
    if (opt.view=="battle-horizon" && game.battle.site()) {
        auto lo=game.battle.site()->centre,hi=lo;
        for (auto& site:game.battle.sites()) {
            lo=glm::min(lo,site.centre);
            hi=glm::max(hi,site.centre);
        }
        const double span=std::max(hi.y-lo.y,hi.x-lo.x)*1.48;
        return game.map.toggle((lo+hi)*.5+glm::dvec2(0.,span*.044),span);
    }
    if (opt.view.starts_with("battle-") && game.battle.site()) return game.map.toggle(game.battle.site()->centre,1500.);
    if (opt.view == "port-terminal") return game.map.toggle(game.at(),3200.);
    if (opt.view == "county-village") return game.map.toggle(game.at(), 3200.0);
    if (opt.view == "outer-coast") return game.map.toggle({}, 5900000.0);
    if (opt.view == "airbase" || opt.view == "pilot") {
        for (const auto& field : game.world.plan().airfields())
            if (field.military) return game.map.toggle(field.gate(), opt.view == "pilot" ? 2800.0 : 36000.0);
    }
    if (opt.view == "ridge-country" || opt.view == "lake-country" || opt.view == "country-lane") game.map.toggle(game.at(), 19500.0);
    else if (metros.empty() || opt.view == "megacity-boundary") game.map.toggle(game.at());
    else game.map.toggle(metros.front().centre, metros.front().radius * 2.45);
}


struct MapScript {
    enum class Step { Start, Select, Click, Arrive, Done };
    Step step = Step::Start;
    glm::dvec2 target{};

    void update(Game& game, const Options& opt, float acted) {
        if (opt.act != "map-travel") return openScriptedMap(game, opt, acted);
        auto& io = ImGui::GetIO();
        switch (step) {
            case Step::Start:
                if (acted < 1.0f) return;
                for (const auto& field : game.world.plan().airfields()) {
                    if (!field.military) continue;
                    target = field.gate();
                    game.map.toggle(game.at());
                    io.AddKeyEvent(ImGuiMod_Shift, true);
                    io.AddKeyEvent(ImGuiKey_A, true);
                    step = Step::Select;
                    return;
                }
                return;
            case Step::Select:
                io.AddKeyEvent(ImGuiKey_A, false);
                io.AddKeyEvent(ImGuiMod_Shift, false);
                step = Step::Click;
                return;
            case Step::Click:
                if (!game.map.captureReady()) return;
                io.AddMousePosEvent(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f);
                io.AddMouseButtonEvent(ImGuiMouseButton_Right, true);
                step = Step::Arrive;
                return;
            case Step::Arrive:
                io.AddMouseButtonEvent(ImGuiMouseButton_Right, false);
                if (game.map.open()) return;
                step = Step::Done;
                return;
            case Step::Done: return;
        }
    }

    bool ready(const Game& game, const Options& opt) const {
        if (opt.act == "map-travel") return step == Step::Done;
        return opt.act != "map" || game.map.captureReady();
    }

    bool verify(const Game& game, const Options& opt) const {
        if (opt.act != "map-travel") return true;
        const double error = glm::distance(target, game.at());
        std::printf("map travel landing error %.3f m, map open %d\n", error, int(game.map.open()));
        return step == Step::Done && !game.map.open() && error < 0.5;
    }
};
