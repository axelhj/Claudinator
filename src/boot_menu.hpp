#pragma once

#include "loading.hpp"
#include "menu.hpp"

#include <chrono>
#include <cstdio>
#include <optional>

class BootMenu {
public:
    BootMenu(bool open, bool playing, std::uint32_t seed) {
        menu.open = open;
        menu.inGame = playing;
        menu.setSeed(seed);
    }

    void present(SDL_Window* window, bool& quit, bool streaming, std::chrono::steady_clock::time_point launched,
                 StartupShaders* shaders=nullptr) {
        const bool waitingForInput = menu.open && !queued_ && !menu.inGame;
        if (waitingForInput) {
            loadingFrame(window, quit, streaming, [&] {
                const auto action = menu.draw(SDL_GetPerformanceCounter());
                if (action == MenuAction::Quit) quit = true;
                if (action == MenuAction::NewGame || action==MenuAction::Demo) {
                    queuedAction_=action;
                    queued_ = menu.seed();
                    started_ = std::chrono::steady_clock::now();
                }
            },shaders);
            if (!shown_) {
                const double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - launched).count();
                std::printf("usable menu in %.2f s\n", elapsed);
                std::fflush(stdout);
                shown_ = true;
            }
        } else {
            loadingFrame(window, quit, streaming, {}, shaders);
        }
    }

    MenuAction action() {
        if (queued_) {
            menu.setSeed(*queued_);
            queued_.reset();
            return queuedAction_;
        }
        const auto choice = menu.draw(SDL_GetPerformanceCounter());
        if (choice == MenuAction::NewGame) started_ = std::chrono::steady_clock::now();
        return choice;
    }

    using Clock = std::chrono::steady_clock;

    void scenePresented(bool playing, Clock::time_point launched, Clock::time_point streaming) {
        const auto now = Clock::now();
        std::printf("first scene frame in %.2f s (%.2f s of initial streaming and frame presentation)\n",
                    std::chrono::duration<double>(now - launched).count(),
                    std::chrono::duration<double>(now - streaming).count());
        if (playing) playable();
        std::fflush(stdout);
    }

    void streamingIdle(Clock::time_point launched) {
        if (idle_) return;
        std::printf("initial streaming idle in %.2f s\n",
                    std::chrono::duration<double>(Clock::now() - launched).count());
        std::fflush(stdout);
        idle_ = true;
    }

    Menu menu;

private:
    void playable() {
        if (!started_) return;
        const double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - *started_).count();
        std::printf("menu start to first playable frame %.2f s\n", elapsed);
        std::fflush(stdout);
        started_.reset();
    }

    MenuAction queuedAction_=MenuAction::None;
    bool shown_ = false;
    bool idle_ = false;
    std::optional<std::uint32_t> queued_;
    std::optional<std::chrono::steady_clock::time_point> started_;
};
