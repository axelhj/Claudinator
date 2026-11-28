#include "missions/mission.hpp"

#include <algorithm>
#include <array>
#include <cstddef>

namespace missions {

glm::vec3 seriesColour(Series s) {
    static constexpr std::array<glm::vec3, kSeries> kColours{{{0.9f, 0.15f, 0.12f},
                                                              {0.2f, 0.8f, 0.25f},
                                                              {0.15f, 0.45f, 0.95f},
                                                              {0.7f, 0.25f, 0.9f},
                                                              {0.98f, 0.8f, 0.1f}}};
    return kColours[std::size_t(s)];
}

void Run::accept() {
    if (state_ != State::Waiting) return;
    state_ = State::Active;
    left_ = m_.time;
}

void Run::quit() {
    if (state_ == State::Active) failWith(Fail::Quit);
}

void Run::failWith(Fail f) {
    state_ = State::Failed;
    fail_ = f;
}

std::optional<glm::dvec2> Run::target() const {
    if (state_ != State::Active || next_ >= int(m_.points.size())) return std::nullopt;
    return m_.points[std::size_t(next_)];
}

void Run::update(const Status& s, float dt) {
    if (state_ != State::Active || m_.points.empty()) return;
    if (m_.time > 0.0f) {
        left_ = std::max(0.0f, left_ - dt);
        if (left_ <= 0.0f) return failWith(Fail::Time);
    }
    if (s.caught && m_.condition == Condition::Chaser) return failWith(Fail::Caught);
    if (s.wrecked && m_.condition == Condition::KeepCar && carrying()) return failWith(Fail::Wrecked);
    if (m_.kind == Kind::Fare) {
        outOfTaxi_ = s.taxi ? 0.0f : outOfTaxi_ + dt;
        if (outOfTaxi_ > kOutOfTaxi) return failWith(Fail::LeftTaxi);
        if (!s.taxi) return;  // the fare gets in and out only with a taxi
    }
    if (m_.condition == Condition::KeepCar && !s.driving) return;
    const glm::dvec2 p = m_.points[std::size_t(next_)];
    if (glm::length(s.at - p) > double(kReach)) return;
    if (++next_ == int(m_.points.size())) state_ = State::Passed;
}

}  // namespace missions
