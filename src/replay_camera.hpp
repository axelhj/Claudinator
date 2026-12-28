#pragma once

#include "camera.hpp"

#include <glm/gtc/constants.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <optional>
#include <utility>
#include <vector>

namespace replay {

struct Controls {
    glm::vec2 mouse{};
    float wheel = 0, forward = 0, right = 0, up = 0;
    bool pause = false;  // key down edge
    float scrub = 0;     // signed recording seconds
};

class Director {
public:
    void start(double first, double last, std::vector<double> impacts, bool helicopter=false) {
        *this = Director{};
        height_ = helicopter ? 10. : 60.;
        spacing_ = helicopter ? 10. : 38.;
        first_ = time_ = std::isfinite(first) ? first : 0.;
        last_ = std::isfinite(last) ? std::max(first_, last) : first_;
        std::erase_if(impacts, [&](double t) {
            return !std::isfinite(t) || t < first_ || t > last_;
        });
        std::sort(impacts.begin(), impacts.end());
        impacts_ = std::move(impacts);
    }

    double height() const { return height_; }

    // Calibrate once against the aircraft at the recorded strike. A bomb
    // may land well behind a fast jet or a missile far ahead of a helicopter.
    void anchor(glm::dvec3 aircraft, glm::dvec3 hit) {
        correction_ = {hit.x-aircraft.x, hit.z-aircraft.z};
    }

    bool advance(float dt, const Controls& input) {
        const double seconds = std::isfinite(dt) ? std::max(double(dt), 0.) : 0.;
        // The operator moves in real time, even at quarter speed or paused.
        const glm::dvec2 axes(unit(input.right), unit(input.forward));
        height_ = std::clamp(height_ + unit(input.up) * 35. * seconds, 2., 3000.);
        travel_ += axes * (seconds * 250. / std::max(1., glm::length(axes)));
        if (std::isfinite(input.mouse.x) && std::isfinite(input.mouse.y))
            look_ += glm::dvec2(input.mouse) * double(Camera::kMouseSensitivity);
        if (std::isfinite(input.wheel))
            fov_ = std::clamp(fov_ * std::pow(.88f, input.wheel),
                              glm::radians(12.f), glm::radians(90.f));
        if (input.pause) paused_ = !paused_;
        if (std::isfinite(input.scrub) && input.scrub != 0.f) {
            time_ = std::clamp(time_ + input.scrub, first_, last_);
            return false; // allow viewing the last frame and scrubbing back
        }
        if (paused_) return false;
        if (impacts_.empty()) time_ = std::min(last_, time_ + seconds);
        else if (seconds * .25 >= last_ - time_) time_ = last_;
        else {
            // Integrate in short midpoint steps so a slow frame can't skip a hit.
            for (double left = seconds; left > 0. && time_ < last_;) {
                const double step = std::min(left, 1. / 60.);
                time_ += step * rate(time_ + .5 * step * rate(time_));
                left -= step;
            }
            time_ = std::min(time_, last_);
        }
        return time_ >= last_;
    }

    double time() const { return time_; }
    float speed() const { return paused_ ? 0.f : float(rate(time_)); }
    bool paused() const { return paused_; }

    void place(Camera& out, glm::dvec3 aircraft, glm::vec3 flightForward,
               std::optional<glm::dvec3> target, const terrain::Island& ground,
               const std::function<double(glm::dvec2, double)>& surface = {}) {
        if (!finite(aircraft)) aircraft = lastAircraft_;
        lastAircraft_ = aircraft;
        const auto aim = target && finite(*target) ? *target : aircraft;
        const glm::dvec2 base(aircraft.x, aircraft.z);
        if (!placed_) {
            // Establish the angle only once. Subsequent turns, seeks and rolls
            // all translate the eye by the aircraft's displacement in world XZ.
            glm::dvec2 forward(flightForward.x, flightForward.z);
            const double n = glm::length(forward);
            forward = std::isfinite(n) && n > .0001 ? forward / n : glm::dvec2(0., -1.);
            offset_ = correction_ - 65. * forward + 38. * glm::dvec2(-forward.y, forward.x);
            yaw_ = std::atan2(-offset_.x, offset_.y);
            face(glm::dvec2(aim.x, aim.z) - base - offset_);
            placed_ = true;
        }

        // Translate along the previous view's ground axes, including when
        // looking almost straight down. Releasing a key preserves the offset.
        const glm::dvec2 right(std::cos(yaw_), std::sin(yaw_));
        offset_ += travel_.x * right + travel_.y * glm::dvec2(right.y, -right.x);
        travel_ = glm::dvec2(0.);
        const auto p = base + offset_;
        const double terrainY = ground.ground(p);
        const double water = ground.inlandWaterLevel(p).value_or(0.);
        const auto surfaceY = std::max({0., terrainY, water});
        const double clearance = std::clamp(.4 * height_, 2., 24.);
        double y = std::max(height_ + profile(ground,p), surfaceY + clearance);
        if (surface) {
            const double roof = surface(p, terrainY);
            if (std::isfinite(roof)) y = std::max(y, roof + 1.5);
        }
        const glm::dvec3 eye(p.x, y, p.y);
        out.place(eye);
        if (!manual_) {
            const auto v = aim - eye;
            const glm::dvec2 flat(v.x, v.z);
            face(flat);
            if (glm::dot(v, v) > 1e-12) pitch_ = std::atan2(v.y, glm::length(flat));
        }
        if (look_ != glm::dvec2(0.)) {
            manual_ = true;
            yaw_ = std::remainder(yaw_ + look_.x, glm::two_pi<double>());
            pitch_ -= look_.y;
            look_ = glm::dvec2(0.);
        }
        constexpr double limit = Camera::kMaxPitch;
        pitch_ = std::clamp(pitch_, -limit, limit);
        out.yaw = float(yaw_);
        out.pitch = float(pitch_);
        out.fovY = fov_;
    }

private:
    // A cubic B-spline over a fixed world grid smooths vertical motion and
    // starts the climb before a ridge. It reproduces a constant grade and
    // gives the same pose on pause, reverse seek and slow-motion playback.
    double profile(const terrain::Island& ground,glm::dvec2 p) {
        const auto grid=p/spacing_;
        const auto cell=glm::floor(grid);
        if (!patch_ || *patch_!=cell) {
            patch_=cell;
            for (int z=0;z<4;++z) for (int x=0;x<4;++x) {
                const auto q=(cell+glm::dvec2(x-1,z-1))*spacing_;
                samples_[z][x]=std::max({0.,ground.ground(q),ground.inlandWaterLevel(q).value_or(0.)});
            }
        }
        const auto weights=[](double t) {
            const double a=1.-t;
            return glm::dvec4(a*a*a,4.-6.*t*t+3.*t*t*t,4.-6.*a*a+3.*a*a*a,t*t*t)/6.;
        };
        const auto u=weights(grid.x-cell.x),v=weights(grid.y-cell.y);
        double h=0.;
        for (int z=0;z<4;++z) h+=v[z]*glm::dot(samples_[z],u);
        return h;
    }

    std::optional<glm::dvec2> patch_;
    std::array<glm::dvec4,4> samples_{};
    double spacing_=38.;
    static double unit(float v) { return std::isfinite(v) ? std::clamp(v, -1.f, 1.f) : 0.; }
    static bool finite(glm::dvec3 v) {
        return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
    }
    void face(glm::dvec2 v) {
        if (glm::dot(v, v) > 1e-12) yaw_ = std::atan2(v.x, -v.y);
    }

    double rate(double t) const {
        // Full speed a second out, quarter speed throughout the blast. Nearby
        // hits share a window without multiplying their slowdowns together.
        const auto next = std::lower_bound(impacts_.begin(), impacts_.end(), t);
        double distance = next == impacts_.end() ? 1. : *next - t;
        if (next != impacts_.begin()) distance = std::min(distance, t - *(next - 1));
        return .25 + .75 * glm::smoothstep(.25, 1., distance);
    }

    std::vector<double> impacts_;
    double height_ = 60.;
    double first_ = 0., time_ = 0., last_ = 0.;
    bool paused_ = false, placed_ = false, manual_ = false;
    glm::dvec3 lastAircraft_{0.};
    glm::dvec2 correction_{0.}, offset_{0.}, travel_{0.}, look_{0.};
    double yaw_ = 0., pitch_ = 0.;
    float fov_ = glm::radians(60.f);
};

} // namespace replay
