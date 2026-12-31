                                                                                   
#pragma once

#include "flyover.hpp"
#include "play.hpp"
#include "options.hpp"

#include <utility>

class StreetBenchmark {
public:
    StreetBenchmark(const town::Plan& plan, glm::dvec2 anchor) : plan_(plan) {
        if (plan.island().planetary()) anchor=plan.startCentre();
        const auto& roads = plan.roads().roads;
        double best = 140.0;
        for (std::size_t i = 0; i < roads.size(); ++i) {
            const auto& road = roads[i];
            if (road.town != plan.starterTown() || road.sidewalk < 1.0 || road.pts.size() < 2) continue;
            traffic::Lane candidate;
            candidate.pts = road.pts;
            traffic::measure(candidate);
            if (candidate.length() < kDistance + kLookAhead) continue;
            const double arc = town::arcLength(road, anchor);
            const double location = glm::distance(candidate.point(arc), anchor);
            if (location >= best) continue;
            best = location;
            road_ = int(i);
            route_ = std::move(candidate);
            start_ = std::clamp(arc - kDistance * 0.5, kLookAhead, route_.length() - kDistance);
            if (start_ + kDistance + kLookAhead > route_.length() ||
                glm::distance(route_.point(start_), anchor) <
                glm::distance(route_.point(start_ + kDistance), anchor)) {
                start_ += kDistance;
                direction_ = -1.0;
            } else {
                direction_ = 1.0;
            }
        }
    }

    bool valid() const { return road_ >= 0; }
    bool done() const { return elapsed_ >= kDuration; }
    glm::dvec2 focus() const { return route_.point(start_ + direction_ * kDistance * 0.5); }

    void pose(Camera& camera) const {
        const double arc = start_ + direction_ * kDistance * std::min(elapsed_ / kDuration, 1.0);
        const auto eye = route_.point(arc), target = route_.point(arc + direction_ * kLookAhead);
        const auto height = [&](glm::dvec2 p) { return town::surfaceHeight(plan_.island(), plan_.roads(), road_, p); };
        camera.place({eye.x, height(eye) + 3.2, eye.y});
        camera.lookAt({float(target.x), float(height(target) + 4.0), float(target.y)});
    }

    void advance(float dt, bool ready, const Renderer& renderer, const World& world, const Play& play,
                 float workMs, std::array<float, 2> presentationMs) {
        const auto size = renderer.sceneSize();
        if (size.x && size != lastSize_) {
            if (lastSize_.x) ++changes_;
            lastSize_ = size;
        }
        if (warmup_ < kWarmup) {
            if (ready) warmup_ += dt;
            return;
        }
        if (dt > worstDt_) {
            worstDt_ = dt;
            worstAt_ = route_.point(start_ + direction_ * kDistance * elapsed_ / kDuration);
        }
        elapsed_ += dt;
        report_.add(dt * 1000.0f, renderer.stats(), world.stats(), workMs, presentationMs);
        cars_ += play.traffic().count();
        pedestrians_ += play.pedestrianCount();
    }

    void print(int width, int height) {
        const double frames = double(report_.ms.size());
        if (frames == 0.0) return;
        const auto a = route_.point(start_), b = route_.point(start_ + direction_ * kDistance);
        std::printf("downtown benchmark: %d x %d, %.0f m at %.1f m/s; (%.0f, %.0f) to (%.0f, %.0f)\n"
                    "                    avg active traffic cars %.1f, pedestrians %.1f\n",
                    width, height, kDistance, kDistance / kDuration, a.x, a.y, b.x, b.y,
                    double(cars_) / frames, double(pedestrians_) / frames);
        std::printf("                    slowest frame %.2f ms at (%.1f, %.1f)\n",
                    worstDt_ * 1000.0f, worstAt_.x, worstAt_.y);
        std::printf("                    final scene %dx%d, %d viewport changes including warmup\n",
                    lastSize_.x, lastSize_.y, changes_);
        report_.print("street-benchmark");
    }

private:
    static constexpr double kDistance = 180.0, kLookAhead = 25.0, kDuration = 20.0, kWarmup = 12.0;
    const town::Plan& plan_;
    traffic::Lane route_;
    int road_ = -1;
    double start_ = 0.0, direction_ = 1.0, warmup_ = 0.0, elapsed_ = 0.0;
    glm::ivec2 lastSize_{};
    int changes_ = 0;
    float worstDt_ = 0.0f;
    glm::dvec2 worstAt_{0.0};
    long long cars_ = 0, pedestrians_ = 0;
    FrameTimeReport report_;
};

// Start with the staged fire-bomb impact. Move the next nine strikes across
// the street at five per simulated second, then let smoke and debris evolve.
// Keep the camera and simulation step fixed even when streaming falls behind.
inline bool advanceProfile(const Options& opt,long settled,FrameTimeReport& report,
                           Play& play,const Camera& camera,const town::Plan& plan) {
    if (settled==30) report=FrameTimeReport{};
    if (!opt.profileBlasts || settled<30) return true;
    const auto frame=settled-30;
    if (play.detonations().empty()) {
        std::fprintf(stderr,"fire-bomb target unavailable\n");
        return false;
    }
    if (frame<60 && frame>0 && frame%6==0) {
        auto at=play.detonations().front().at;
        at.x+=12.*double(frame/6);
        at.y=plan.island().ground({at.x,at.z})+1.;
        play.bombBurst(at,{0,-1,0});
    }
    play.spectatorFires(camera.precisePosition(),1.f/30.f);
    return true;
}

inline void reportFrames(const Options& opt,const Renderer& renderer,FrameTimeReport& gameplay) {
    if (opt.frames > 0 || opt.profileView) {
        const auto size = renderer.sceneSize();
        std::printf("final scene %dx%d%c", size.x, size.y, 10);
        std::printf("draw-distance budget %.0f%%, trees %.0f / %.0f m, canopy end %.0f m%c", renderer.drawDistanceScale() * 100.0f, renderer.stats().treeMeshRadius,
                    renderer.treeDetail().farDistance() * renderer.drawDistanceScale(), gen::kTreeCanopyEnd * renderer.drawDistanceScale(), 10);
        if (opt.profileView) renderer.stats().plantLoad.print();
        gameplay.print(opt.profileBlasts ? "bomb impacts" : opt.profileView ? "settled view" : opt.play ? "gameplay second half" : "view second half");
    }
}

inline bool prepareBenchmark(std::optional<StreetBenchmark>& street,const Options& opt,
                             const town::Plan& plan,glm::vec3 target,Camera& camera) {
    if (opt.streetBenchmark) {
        street.emplace(plan, glm::dvec2(target.x, target.z));
        if (!street->valid()) { std::fprintf(stderr, "no suitable downtown benchmark road\n"); return false; }
        street->pose(camera);
    }
    return true;
}
