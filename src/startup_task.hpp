#pragma once

#include <algorithm>
#include <atomic>
#include <thread>
#include <vector>
#include <chrono>
#include <future>
#include <utility>

// SDL and the menu stay on the calling thread while the worker owns the scene renderer.
template<class Work, class Poll>
auto startupTask(Work work,Poll poll) {
    auto task=std::async(std::launch::async,std::move(work));
    while (task.wait_for(std::chrono::milliseconds(12))!=std::future_status::ready) poll();
    return task.get();
}

// Observe only the startup worker. The UI samples a single consistent
// phase and completed count, including while the driver compiles a pipeline.
class ShaderProgress {
public:
    struct Step {
        unsigned done;
        bool pipeline;
        bool operator==(const Step&) const = default;
        const char* text() const { return pipeline ? "Setting up pipeline" : "Compiling shaders"; }
    };

    struct Watch {
        explicit Watch(ShaderProgress& progress) : previous(std::exchange(observer,&progress)) {}
        ~Watch() { observer=previous; }
        ShaderProgress* previous;
    };

    static void startingPipeline() {
        if (observer) observer->state.fetch_or(1,std::memory_order_relaxed);
    }
    static void finishedPipeline() {
        if (observer) observer->state.fetch_add(1,std::memory_order_relaxed);
    }
    static ShaderProgress* tracking() { return observer; }
    void workerFinished() { state.fetch_add(2,std::memory_order_relaxed); }
    void endBatch() { state.fetch_and(~1u,std::memory_order_relaxed); }
    Step current() const {
        const auto n=state.load(std::memory_order_relaxed);
        return {n/2,bool(n%2)};
    }

private:
    inline static thread_local ShaderProgress* observer=nullptr;
    std::atomic<unsigned> state{0};
};

constexpr unsigned pipelineWorkers(unsigned available) {
    return std::max(2u,unsigned(4ull*available/5));
}

// The calling thread participates. Joining all workers on both success and
// failure keeps render passes and layouts alive until the last driver call.
template<class Work>
void buildPipelines(unsigned count,Work work,unsigned cores=std::thread::hardware_concurrency()) {
    if (!count) return;
    auto* progress=ShaderProgress::tracking();
    ShaderProgress::startingPipeline();
    std::atomic<unsigned> next{0};
    const auto run=[&] {
        for (;;) {
            auto index=next.fetch_add(1,std::memory_order_relaxed);
            if (index>=count) return;
            work(index);
            if (progress) progress->workerFinished();
        }
    };
    std::vector<std::future<void>> tasks;
    const auto workers=std::min(count,pipelineWorkers(cores));
    for (unsigned i=1;i<workers;++i) {
        try { tasks.push_back(std::async(std::launch::async,run)); }
        catch (const std::system_error&) { break; }
    }
    run();
    for (auto& task:tasks) task.get();
    if (progress) progress->endBatch();
}
