#include "play.hpp"

#include "spawn_view.hpp"

void Play::updateGraphs(glm::dvec2 at) {
    constexpr std::chrono::seconds now(0);
    if (plan_.metro().metros().empty()) {
        if (lanes_.valid() && lanes_.wait_for(now) == std::future_status::ready)
            traffic_.setLanes(std::make_shared<const traffic::Lanes>(lanes_.get()));
        if (crowd_ && walks_.valid() && walks_.wait_for(now) == std::future_status::ready)
            crowd_->setWalks(std::make_shared<const traffic::Lanes>(walks_.get()));
        return;
    }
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
        return GraphWindow{cell, traffic::buildLanes(plan_, &roads), crowd::buildSidewalks(plan_, &roads)};
    });
}

void Play::populate(const Camera& camera, float aspect, float dt) {
    if (!player_ || spawnPending_ || !loaded({focus_.x, focus_.z})) return;
    const SpawnView view(camera, aspect);
    const int budget = populationBoost_ > 0.0f ? 4 : 1;
    if (traffic_.ready() || (crowd_ && crowd_->ready())) populationBoost_ -= dt;
    const auto isLoaded = [this](glm::dvec2 p) { return loaded(p); };
    if (crowd_) crowd_->populate(focus_, isLoaded, &view, budget);
    std::vector<traffic::Obstacle> others;
    cars_.obstacles(others);
    if (crowd_) crowd_->obstacles(others);
    traffic_.populate(focus_, isLoaded, std::move(others), view, budget, driving());
}

