                                                                                              
                                                                                             
                                                                                            
                                                     
#pragma once

#include <glad/gl.h>

#include <array>
#include <utility>

template <int Sections>
class GpuTimer {
public:
    static constexpr int kLag = 4, kMaxMarks = 16;

    void init() {
        for (Slot& s : slots_) glCreateQueries(GL_TIMESTAMP, kMaxMarks + 1, s.queries.data());
        ready_ = true;
    }
    ~GpuTimer() { release(); }
    GpuTimer() = default;
    GpuTimer(GpuTimer&& o) noexcept { *this = std::move(o); }
    GpuTimer& operator=(GpuTimer&& o) noexcept {
        if (this != &o) {
            release();
            slots_ = o.slots_;
            ms_ = o.ms_;
            frame_ = o.frame_;
            ready_ = std::exchange(o.ready_, false);
            current_ = nullptr;                                 
        }
        return *this;
    }

    void begin() {
        if (!ready_) return;
        Slot& s = slots_[std::size_t(frame_++ % kLag)];
        GLint available = GL_FALSE;
        if (s.marks > 0) glGetQueryObjectiv(s.queries[std::size_t(s.marks)], GL_QUERY_RESULT_AVAILABLE, &available);
        if (s.marks > 0 && available) {
            ms_.fill(0.0f);
            GLuint64 prev = 0, t = 0;
            glGetQueryObjectui64v(s.queries[0], GL_QUERY_RESULT, &prev);
            for (int k = 0; k < s.marks; ++k) {
                glGetQueryObjectui64v(s.queries[std::size_t(k + 1)], GL_QUERY_RESULT, &t);
                ms_[std::size_t(s.labels[std::size_t(k)])] += float(double(t - prev) * 1e-6);
                prev = t;
            }
        }
        s.marks = 0;
        current_ = &s;
        glQueryCounter(s.queries[0], GL_TIMESTAMP);
    }
    void mark(int section) {
        if (!current_ || current_->marks >= kMaxMarks) return;
        const std::size_t k = std::size_t(current_->marks++);
        current_->labels[k] = section;
        glQueryCounter(current_->queries[k + 1], GL_TIMESTAMP);
    }
    const std::array<float, Sections>& ms() const { return ms_; }

private:
    void release() {
        if (ready_)
            for (Slot& s : slots_) glDeleteQueries(kMaxMarks + 1, s.queries.data());
        ready_ = false;
    }
    struct Slot {
        std::array<GLuint, kMaxMarks + 1> queries{};
        std::array<int, kMaxMarks> labels{};
        int marks = 0;
    };
    std::array<Slot, kLag> slots_{};
    Slot* current_ = nullptr;
    std::array<float, Sections> ms_{};
    long long frame_ = 0;
    bool ready_ = false;
};
