#pragma once
#include "boarding.hpp"
#include <glm/gtc/matrix_transform.hpp>
#include <cstdint>
#include <algorithm>

namespace crowd {
struct CarTarget {
    std::uint64_t id;
    gen::Model model;
    glm::mat4 body{1};
    glm::vec3 velocity{0};
    glm::vec3 door() const { return glm::vec3(body * glm::vec4(boarding::Sequence::seated(model).standing(), 1)); }
};
class CarResponse {
  public:
    void cancel() {
        sequence_.reset();
        arrived_ = false;
        held_ = cooldown_ = 0;
        ejected_ = punch_ = false;
        id_.reset();
        exit_.reset();
    }
    void update(const CarTarget *target, glm::vec3 actor, float dt, bool allowPull) {
        exit_.reset();
        punch_ = false;
        if (!target || glm::length(target->velocity) > 1.0f) {
            cancel();
            return;
        }
        if (!id_ || *id_ != target->id) {
            cancel();
            id_ = target->id;
        }
        cooldown_ = std::max(0.0f, cooldown_ - dt);
        const float gap = glm::distance(actor, target->door());
        if (gap > 1.15f) {
            arrived_ = false;
            held_ = 0;
            sequence_.reset();
        }
        if (gap < .65f) arrived_ = true;
        if (!arrived_) return;
        held_ += dt;
        if (cooldown_ <= 0 && !sequence_) {
            punch_ = true;
            cooldown_ = .8f;
        }
        if (held_ > .8f && allowPull && !sequence_ && !ejected_) {
            sequence_ =
                boarding::Sequence::in(target->model, boarding::Sequence::seated(target->model).standing(), true);
        }
        if (!allowPull) sequence_.reset();
        if (sequence_) {
            sequence_->update(dt);
            if (const auto out = sequence_->takeDriverOut()) {
                exit_ = out;
                ejected_ = true;
                sequence_.reset();
            }
        }
    }
    bool arrived() const { return arrived_; }
    bool punch() const { return punch_; }
    const std::optional<boarding::Sequence> &sequence() const { return sequence_; }
    const std::optional<boarding::Person> &exit() const { return exit_; }

  private:
    std::optional<std::uint64_t> id_;
    std::optional<boarding::Sequence> sequence_;
    std::optional<boarding::Person> exit_;
    float held_ = 0, cooldown_ = 0;
    bool arrived_ = false, punch_ = false, ejected_ = false;
};
struct CarInteraction {
    CarTarget target;
    float door = 0;
    std::optional<boarding::Person> driver, exit;
};
} // namespace crowd
