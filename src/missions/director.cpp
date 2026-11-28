#include "missions/director.hpp"

#include "gen/road_mesh.hpp"
#include "missions/generate.hpp"

#include <array>
#include <limits>
#include <utility>

namespace missions {

Director::Director(const town::Plan& plan, std::filesystem::path progressFile)
    : plan_(plan), seed_(plan.island().seed()), missions_(generateMissions(plan)),
      progress_(std::move(progressFile)) {}

glm::dvec3 Director::ground(glm::dvec2 p) const { return {p.x, gen::roadHeight(plan_.island(), p), p.y}; }

bool Director::start(int id) {
    if (id < 0 || id >= int(missions_.size()) || !open(missions_[std::size_t(id)])) return false;
    run_.emplace(missions_[std::size_t(id)]);
    run_->accept();
    return true;
}

void Director::update(const Status& s, float dt) {
    if (!run_) return;
    run_->update(s, dt);
    if (run_->state() == State::Passed) {
        progress_.pass(seed_, run_->mission().id);
        if (progress_.count(seed_) == kMissions) progress_.award(seed_);
    }
    if (run_->state() == State::Passed || run_->state() == State::Failed) run_.reset();
}

std::vector<Marker> Director::markers(glm::dvec2 player) const {
    std::vector<Marker> out;
    if (run_) {
        if (const auto t = run_->target())
            out.push_back({ground(*t), seriesColour(run_->mission().series), true});
        return out;
    }
    for (const Mission& m : missions_)
        if (m.series != Series::Taxi && open(m) && glm::length(m.start - player) < kBeaconRange)
            out.push_back({ground(m.start), seriesColour(m.series), false});
    return out;
}

std::vector<Blip> Director::blips(glm::dvec2 player) const {
    std::vector<Blip> out;
    if (run_) {
        if (const auto t = run_->target()) out.push_back({*t, seriesColour(run_->mission().series), true});
        return out;
    }
    std::array<const Mission*, kSeries> nearest{};
    std::array<double, kSeries> best;
    best.fill(std::numeric_limits<double>::max());
    for (const Mission& m : missions_) {
        const double d = glm::length(m.start - player);
        const std::size_t s = std::size_t(m.series);
        if (m.series != Series::Taxi && open(m) && d < best[s]) best[s] = d, nearest[s] = &m;
    }
    for (const Mission* m : nearest)
        if (m) out.push_back({m->start, seriesColour(m->series), false});
    return out;
}

}  // namespace missions
