#pragma once

#include "app_window.hpp"
#include "renderer.hpp"

#include <chrono>

// A single GPU frame may overlap the following simulation tick.
// Fence before touching renderer resources, changing scene or leaving play.
class FrameSubmission {
    using Clock=std::chrono::steady_clock;
    Renderer& renderer_;
    Clock::time_point started_;
    float waiting_=0.f,previousWait_=0.f;
    bool pending_=false;
public:
    explicit FrameSubmission(Renderer& renderer):renderer_(renderer) {}
    FrameSubmission(const FrameSubmission&)=delete;
    FrameSubmission& operator=(const FrameSubmission&)=delete;
    ~FrameSubmission() { finish(); }

    void begin() {
        started_=Clock::now();
        previousWait_=waiting_;
        waiting_=0.f;
    }

    void finish() {
        if (!pending_) return;
        pending_=false;
        const auto start=Clock::now();
        finishWindowFrame();
        renderer_.collectGpuTimes();
        waiting_+=std::chrono::duration<float,std::milli>(Clock::now()-start).count();
    }

    float work() const {
        return std::chrono::duration<float,std::milli>(Clock::now()-started_).count()-waiting_;
    }

    std::array<float,2> timing() const {
        auto result=presentationTiming();
        result[1]+=previousWait_;
        return result;
    }

    void submit(SDL_Window* window,bool overlap) {
        pending_=presentWindow(window,overlap);
        if (!pending_) renderer_.collectGpuTimes();
    }
};
