#include "play.hpp"

#include "spawn_view.hpp"

void Play::updateGraphs(glm::dvec2 at) {
    constexpr std::chrono::seconds now(0);
    const glm::ivec2 cell = town::layoutAt(at);
    if (graphPending_.valid() && graphPending_.wait_for(now) == std::future_status::ready) {
        GraphWindow result = graphPending_.get();
        graphAt_ = result.cell;
        traffic_.setLanes(std::make_shared<const traffic::Lanes>(std::move(result.lanes)));
        if (crowd_) crowd_->setWalks(std::make_shared<const traffic::Lanes>(std::move(result.walks)));
    }
    if (graphPending_.valid() || graphAt_ == cell) return;
    graphPending_ = std::async(std::launch::async, [this, cell] {
        const glm::dvec2 centre = town::layoutCentre(cell);
        constexpr double reach = town::kLayoutSize * 0.5 + 320.0;
        const auto roads = plan_.roadsNear(centre - reach, centre + reach);
        return GraphWindow{cell, traffic::buildLanes(plan_, &roads),
                           people_ ? crowd::buildSidewalks(plan_, &roads) : traffic::Lanes{}};
    });
}

void Play::populate(const Camera& camera, float aspect, float dt, bool loading) {
    if (!player_ || spawnPending_ || (!flying() && !loaded({focus_.x, focus_.z}))) return;
    const auto mode = arrival_ || loading ? SpawnView::Mode::Arrival : SpawnView::Mode::Gameplay;
    populateAround(focus_, SpawnView(camera, aspect, mode), dt);
}

void Play::populateAround(glm::vec3 focus, const SpawnView& view, float dt) {
    const bool debug = view.debugFlight();
    // A previous district's graph can still be active while the new one builds.
    const bool ready = graphAt_ == town::layoutAt({focus.x, focus.z});
    if (arrival_ && !ready) return;
    const int steadyBudget = debug || populationBoost_ > 0.0f ? 4 : 1;
    const int budget = arrival_ ? 64 : steadyBudget;
    arrival_ = false;
    if (ready) populationBoost_ -= dt;
    const auto isLoaded = [this](glm::dvec2 p) { return loaded(p); };
    if (crowd_) crowd_->populate(focus, isLoaded, &view, budget);
    std::vector<traffic::Obstacle> others;
    cars_.obstacles(others);
    if (crowd_) crowd_->obstacles(others);
    const auto* aircraft = debug ? nullptr : planes_.flown();
    const float speed = aircraft ? glm::length(aircraft->velocity()) : 0.0f;
    const int trafficBudget = std::max(budget, std::clamp(int(speed / 28.0f), 1, 8));
    traffic_.populate(focus, isLoaded, std::move(others), view, trafficBudget, !debug && driving(), aircraft != nullptr);
}

void Play::landFromDebugFlight(const Camera& camera, bool resumeMission) {
    arrival_ = true;
    if (resumeMission && player_) return;
    const auto eye = camera.precisePosition();
    spawn({eye.x, eye.z}, camera.yaw);
}

void Play::debugFlight(const Camera& camera, float dt) {
    const auto eye = camera.precisePosition();
    const glm::dvec2 at(eye.x, eye.z);
    streamColliders(at, true);
    if (!loaded(at)) return;
    updateGraphs(at);
    // Keep population distances horizontal even when the camera is high above town.
    const glm::vec3 focus(eye.x, plan_.island().ground(at), eye.z);
    const auto isLoaded = [this](glm::dvec2 p) { return loaded(p); };
    std::vector<traffic::Obstacle> others;
    cars_.obstacles(others);
    if (crowd_) crowd_->obstacles(others);
    traffic_.update(focus, isLoaded, others, dt, true);
    if (crowd_) {
        std::vector<traffic::Obstacle> moving;
        cars_.obstacles(moving);
        traffic_.obstacles(moving);
        crowd_->update(focus, {}, {}, isLoaded, moving, dt, true);
        crowd_->takeMeleeDamage();
        crowd_->takeShots();
    }
    traffic_.drive(dt);
    const int steps = world_.due(dt);
    for (int i = 0; i < steps; ++i) {
        cars_.drive({.handbrake = true, .brake = true}, phys::World::kStep);
        world_.step();
        traffic_.afterStep();
        cars_.afterStep();
    }
    kicks_.apply(world_, dt);
    cars_.update(focus);
    populateAround(focus, SpawnView(camera, 1.0f, SpawnView::Mode::DebugFlight), dt);
}
