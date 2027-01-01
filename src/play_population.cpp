#include "play.hpp"
#include "air_travel.hpp"
#include "province.hpp"

#include "spawn_view.hpp"

glm::dvec3 Play::travelPosition() const {
    if (flying()) return plane()->precisePosition();
    if (boating()) return boat()->precisePosition();
    if (driving()) return car()->precisePosition();
    if (player_ && !riding()) return player_->position();
    return focus_;
}

void Play::crossOcean(const Play& old,glm::dvec3 shift) {
    const auto pos=old.travelPosition()+shift;
    player_=std::make_unique<phys::Player>(world_,pos);
    player_->face(old.yaw());
    if (old.flying()) planes_.crossOcean(old.planes_,shift);
    else if (old.boating()) boats_.crossOcean(old.boats_,shift);
    else if (old.driving()) {
        cars_.transferDriver(old.cars_,pos);
        if (shift==glm::dvec3(0.) && old.recovery_.matches(*old.car())) {
            recovery_=old.recovery_;
            recovery_.rebind(*car());
        }
        board_=boarding::Sequence::seated(cars_.drivenModel());
    } else player_->teleport(pos,old.player_->velocity());
    rememberVehicle();
    health_=old.health_; outfit_=old.outfit_; time_=old.time_; waterTime_=old.waterTime_;
    descent_=old.descent_; drive_=old.drive_; settledSteps_=old.settledSteps_;
    if (old.riding() && shift==glm::dvec3(0.)) riding_=trains_.resume(old.trains_.rider(old.riding_),time_);
    follow_=old.follow_; followOrigin_=old.followOrigin_+shift;
    focus_=glm::vec3(pos);
    spawnAt_={pos.x,pos.z}; spawnPending_=false;
}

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
    debugLanding_ = true;
}

void Play::debugFlight(const Camera& camera, float dt) {
    const auto eye = camera.precisePosition();
    const glm::dvec2 at(eye.x, eye.z);
    streamColliders(at, true);
    spectatorFires(eye,dt);
    if (!loaded(at)) return;
    updateGraphs(at);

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
    planes_.suspend();
    traffic_.drive(dt);
    const int steps = world_.due(dt);
    for (int i = 0; i < steps; ++i) {
        cars_.drive({.handbrake = true, .brake = true}, phys::World::kStep);
        world_.step();
        traffic_.afterStep();
        cars_.afterStep();
    }
    kicks_.apply(world_, dt);
    cars_.hurt(kicks_.crashes(),dt);
    explosions();
    cars_.update(focus);
    populateAround(focus, SpawnView(camera, 1.0f, SpawnView::Mode::DebugFlight), dt);
}

bool Play::arrivalReady(glm::dvec2 at) const {
    for (double z : {-72.0, 72.0})
        for (double x : {-72.0, 72.0})
            if (plan_.bounds().contains(grid::cellAt(at.x + x, at.y + z)) && !loaded(at + glm::dvec2(x, z)))
                return false;
    return loaded(at);
}

void Play::teleport(glm::dvec2 at, Camera& camera) {
    closeInterior();
    const auto& land = plan_.island();
    const auto dry = [&](glm::dvec2 p) {
        return plan_.bounds().contains(grid::cellAt(p.x, p.y)) && land.ground(p) > 0.2 && !land.inlandWaterLevel(p);
    };


    // A swimmer can land directly on a world-map click. Cars still seek
    // nearby land, but an empty sea window has no fallback town.
    if (!flying() && !boating() && (!plan_.frame().streaming || driving()) && !dry(at)) {
        bool bridge = false;
        for (const auto& deck : plan_.roads().viaducts) {
            const auto& road = plan_.roads().roads[deck.road];
            if (!plan_.roads().near(deck.road, at, road.width)) continue;
            for (std::size_t k = 1; k < road.pts.size(); ++k)
                if (town::segmentDistance(at, road.pts[k - 1], road.pts[k]) < road.width * 0.5)
                    bridge = true;
        }
        if (!bridge) {
            auto best=at;
            double radius=town::province::span;
            for (const auto& place : plan_.towns()) {
                const auto distance=glm::distance(at,place.centre);
                if (distance<radius) best=place.centre,radius=distance;
            }
            for (double r=6.;r<radius;r*=1.6) {
                for (int i = 0; i < 24; ++i) {
                    const double a = i * 6.283185307179586 / 24;
                    const auto q = at + glm::dvec2(std::cos(a), std::sin(a)) * r;
                    if (!dry(q)) continue;
                    auto wet = at;
                    best=q;
                    radius=r;
                    while (glm::distance(wet, best) > 4.0) {
                        const auto mid = (wet + best) * 0.5;
                        if (dry(mid)) best = mid;
                        else wet = mid;
                    }
                    break;
                }
            }
            if (best==at && driving()) cars_.leave();
            at=best;
        }
    }
    spawn(at, camera.yaw);
    mapArrival_ = arrival_ = true;
    drive_ = {};
    planes_.setInput({});
    camera.place({at.x, std::max(0.0, land.ground(at)) + 3.0, at.y});
}

glm::dvec3 Play::moveToDestination(glm::dvec3 feet) {
    if (auto* plane = planes_.flown()) {
        const double ground = std::max(0.0, plan_.island().ground({feet.x, feet.z}));
        feet.y = std::max(feet.y, ground) + std::max(plane->heli() ? 50.0f : 220.0f, plane->altitude());
        plane->teleport(feet);
    } else if (auto* car = cars_.driven()) {
        if (const auto saved=recovery_.pending) {
            // Use the recorded deck even if another road crosses overhead.
            feet=saved->position+glm::dvec3(0,.085,0);
            car->teleport(feet,saved->forward);
            recovery_.pending.reset();
            carCam_.select(carCam_.view);
            return feet;
        }
        const auto half = car->spec().half;
        const auto rot = glm::mat3(car->body(1.0f));
        for (const double side : {-1.0, 1.0})
            for (const double end : {-1.0, 1.0}) {
                const auto p = feet + glm::dvec3(rot[0]) * (side * half.x) + glm::dvec3(rot[2]) * (end * half.z);
                feet.y = std::max(feet.y, world_.groundBelow(p.x, p.z, float(feet.y + 1600), float(feet.y - 1)) + 0.08);
            }
        car->teleport(feet);
    } else if (auto* boat = boats_.driven()) {
        feet.y = std::max(0.0, feet.y + 0.8);
        boat->teleport(feet);
    }
    return feet;
}

bool Play::spawnAtStation(int station,bool airport) {
    const auto target=town::travel::arrival(plan_,station,airport);
    if (!target) return false;
    spawn({target->at.x,target->at.z},target->yaw());
    spawnFloor_=float(target->at.y);
    return true;
}

bool Play::atAirTicket() const {
    return unmounted() && town::travel::atAirport(plan_,player_->position());
}
