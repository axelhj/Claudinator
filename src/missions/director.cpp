#include "missions/director.hpp"

#include "gen/road_parts.hpp"
#include "missions/generate.hpp"

#include <utility>

namespace missions {

Director::Director(const town::Plan& plan, std::filesystem::path progressFile,
                   const std::filesystem::path& legacy)
    : plan_(plan), seed_(plan.frame().worldSeed), missions_(generateMissions(plan)),
      progress_(std::move(progressFile), seed_, legacy) {}

glm::dvec3 Director::ground(glm::dvec2 p, bool sidewalk) const {
    // Match the near street surface even where a graded road flattens
    // the pavement. Each offer or objective needs just one local query.
    auto& cache = sidewalk ? kerb_ : street_;
    for (const auto& q : cache)
        if (p.x == q.x && p.y == q.z) return q;
    const auto cell = grid::cellAt(p.x,p.y);
    gen::roadparts::StreetSurface surface(plan_.roads(),grid::cellOrigin(cell));
    const auto nearby = plan_.roadsNear(cell, 58.);
    for (const auto& ref : nearby.roads) surface.add(*ref.road);
    const double y = surface.height(p,gen::roadHeight(plan_.island(),p),.02,0.);
    return cache.emplace_back(p.x, y + (sidewalk ? gen::kKerbHeight : 0.), p.y);
}

bool Director::start(int id, Seat vehicle) {
    if (run_ || !vehicle || id < 0 || id >= int(missions_.size()) || !open(missions_[std::size_t(id)])) return false;
    run_.emplace(missions_[std::size_t(id)]);
    return run_->accept(vehicle);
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

std::vector<Marker> Director::markers(glm::dvec2 player, bool seated) const {
    std::vector<Marker> out;
    if (run_) {
        if (const auto t = run_->target())
            out.push_back({ground(*t,false), seriesColour(run_->mission().series), true});
        return out;
    }
    for (const Mission& m : missions_)
        if (m.series != Series::Taxi && offered(m) && glm::length(m.start - player) < kBeaconRange)
            out.push_back({ground(m.start,true), seriesColour(m.series), false});
    if (const int f = nextFare(); seated && f >= 0)
        out.push_back({ground(missions_[std::size_t(f)].start,true), seriesColour(Series::Taxi), false});
    return out;
}

std::vector<Blip> Director::blips(glm::dvec2, bool seated) const {
    std::vector<Blip> out;
    if (run_) {
        if (const auto t = run_->target()) out.push_back({*t, seriesColour(run_->mission().series), true});
        return out;
    }
    for (const Mission& m : missions_)
        if (m.series != Series::Taxi && offered(m)) out.push_back({m.start, seriesColour(m.series), false});
    if (const int f = nextFare(); seated && f >= 0)
        out.push_back({missions_[std::size_t(f)].start, seriesColour(Series::Taxi), true});
    return out;
}

}                       
