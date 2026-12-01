#include "missions/director.hpp"

#include "gen/road_mesh.hpp"
#include "missions/generate.hpp"

#include <utility>

namespace missions {

Director::Director(const town::Plan& plan, std::filesystem::path progressFile)
    : plan_(plan), seed_(plan.frame().worldSeed), missions_(generateMissions(plan)),
      progress_(std::move(progressFile)) {}

glm::dvec3 Director::ground(glm::dvec2 p) const { return {p.x, gen::roadHeight(plan_.island(), p), p.y}; }

bool Director::start(int id) {
    if (id < 0 || id >= int(missions_.size()) || !open(missions_[std::size_t(id)])) return false;
    run_.emplace(missions_[std::size_t(id)]);
    run_->accept();
    return true;
}

void Director::update(const Status& s, float dt) {
    outcome_.age += dt;
    if (trophyAge_ >= 0.0f) trophyAge_ += dt;
    if (!run_) return;
    run_->update(s, dt);
    finish();
}

void Director::fail(Fail f) {
    if (!run_) return;
    run_->fail(f);
    finish();
}

void Director::finish() {
    const State st = run_->state();
    if (st != State::Passed && st != State::Failed) return;
    if (st == State::Passed) {
        progress_.pass(seed_, run_->mission().id);
        if (progress_.count(seed_) == kMissions && !progress_.trophy(seed_)) progress_.award(seed_), trophyAge_ = 0.0f;
    }
    outcome_ = {run_->mission().id, st, run_->fail(), 0.0f};
    run_.reset();
}

int Director::nextFare() const { return offer(Series::Taxi); }

int Director::offer(Series s) const {
    for (const Mission& m : missions_)
        if (m.series == s && open(m)) return m.id;
    return -1;
}

std::vector<Marker> Director::markers(glm::dvec2 player, bool taxi) const {
    std::vector<Marker> out;
    if (run_) {
        if (const auto t = run_->target())
            out.push_back({ground(*t), seriesColour(run_->mission().series), true});
        return out;
    }
    for (const Mission& m : missions_)
        if (m.series != Series::Taxi && offered(m) && glm::length(m.start - player) < kBeaconRange)
            out.push_back({ground(m.start), seriesColour(m.series), false});
    if (const int f = nextFare(); taxi && f >= 0)
        out.push_back({ground(missions_[std::size_t(f)].start), seriesColour(Series::Taxi), false});
    return out;
}

std::vector<Blip> Director::blips(glm::dvec2, bool taxi) const {
    std::vector<Blip> out;
    if (run_) {
        if (const auto t = run_->target()) out.push_back({*t, seriesColour(run_->mission().series), true});
        return out;
    }
    for (const Mission& m : missions_)
        if (m.series != Series::Taxi && offered(m)) out.push_back({m.start, seriesColour(m.series), false});
    if (const int f = nextFare(); taxi && f >= 0)  // in a taxi: the next fare, arrowed
        out.push_back({missions_[std::size_t(f)].start, seriesColour(Series::Taxi), true});
    return out;
}

}  // namespace missions
