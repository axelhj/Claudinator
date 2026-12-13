                                                                                            
                                                                   
#pragma once

#include <glm/glm.hpp>

#include <algorithm>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <stop_token>
#include <thread>
#include <vector>

class Workers {
public:
    explicit Workers(int threads) {
        for (int i = 0; i < std::max(threads, 1); ++i)
            threads_.emplace_back([this](std::stop_token stop) { loop(stop); });
    }
    ~Workers() {
        for (std::jthread& t : threads_) t.request_stop();
        wake_.notify_all();
        threads_.clear();          
    }
    Workers(const Workers&) = delete;
    Workers& operator=(const Workers&) = delete;

    void setFocus(glm::dvec2 focus, glm::dvec2 lookAhead = glm::dvec2(0.0)) {
        std::lock_guard lock(mutex_);
        focus_ = focus;
        lookAhead_ = focus + lookAhead;
    }
                                                                                                 
    void submit(std::uint64_t key, glm::dvec2 at, std::function<void()> run) {
        {
            std::lock_guard lock(mutex_);
            queue_.push_back({key, at, std::move(run)});
        }
        wake_.notify_one();
    }
                                                                                  
    bool cancel(std::uint64_t key) {
        std::lock_guard lock(mutex_);
        const auto n = std::erase_if(queue_, [key](const Job& j) { return j.key == key; });
        return n > 0;
    }
                              
    std::size_t busy() const {
        std::lock_guard lock(mutex_);
        return queue_.size() + running_;
    }

private:
    struct Job {
        std::uint64_t key;
        glm::dvec2 at;
        std::function<void()> run;
    };

    void loop(std::stop_token stop) {
        std::unique_lock lock(mutex_);
        while (true) {
            wake_.wait(lock, stop, [this] { return !queue_.empty(); });
            if (stop.stop_requested()) return;
                                                                         
            auto best = std::min_element(queue_.begin(), queue_.end(),
                                         [this](const Job& a, const Job& b) {
                                             const auto score = [this](glm::dvec2 at) {
                                                 const auto now = at - focus_, next = at - lookAhead_;
                                                 return std::min(glm::dot(now, now), 1.22 * glm::dot(next, next));
                                             };
                                             const double before = score(a.at), after = score(b.at);
                                             return before == after ? a.key < b.key : before < after;
                                         });
            Job job = std::move(*best);
            queue_.erase(best);
            ++running_;
            lock.unlock();
            job.run();
            lock.lock();
            --running_;
        }
    }

    mutable std::mutex mutex_;
    std::condition_variable_any wake_;
    std::vector<Job> queue_;
    std::size_t running_ = 0;
    glm::dvec2 focus_{0.0}, lookAhead_{0.0};
    std::vector<std::jthread> threads_;                                                      
};
