#pragma once

#include <chrono>
#include <future>
#include <utility>

// SDL belongs to the calling thread. The worker has exclusive use of
// the renderer until get() returns, including during driver compilation.
template<class Work, class Poll>
auto startupTask(Work work,Poll poll) {
    auto task=std::async(std::launch::async,std::move(work));
    while (task.wait_for(std::chrono::milliseconds(12))!=std::future_status::ready) poll();
    return task.get();
}
