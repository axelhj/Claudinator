#include "play.hpp"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <utility>

namespace {

using grid::key;

}  // namespace

Play::Play(const town::Plan& plan, const People* people)
    : plan_(plan),
      people_(people),
      traffic_(world_, plan.seed()) {
    if (plan.metro().metros().empty()) {
        lanes_ = std::async(std::launch::async, [&plan] { return traffic::buildLanes(plan); });
        if (people) walks_ = std::async(std::launch::async, [&plan] { return crowd::buildSidewalks(plan); });
    }
    if (people) animator_.emplace(people->rig(0)), crowd_.emplace(*people, world_, plan.seed());
    if (crowd_) crowd_->setBusy([&plan](glm::dvec2 p) { return crowd::footfall(plan, p); });
}

Play::~Play() {
    for (auto& [k, c] : cells_) workers_.cancel(k);
}

glm::dvec2 Play::onSidewalk(const town::Plan& plan, glm::dvec2 p, float& yaw) {
    const auto nearby = plan.roadsNear(p - 430.0, p + 430.0);
    const auto clear = [&](glm::dvec2 q) {  // off every carriageway, with a little room
        for (const auto& [road, index] : nearby.roads)
            for (std::size_t k = 1; k < road->pts.size(); ++k)
                if (town::segmentDistance(q, road->pts[k - 1], road->pts[k]) < road->width * 0.5 + 0.4) return false;
        return true;
    };
    glm::dvec2 best = p, along(0.0);
    double bestD = 400.0;
    for (const auto& ref : nearby.roads) {
        const auto& r = *ref.road;
        if (r.sidewalk < 1.0) continue;
        for (std::size_t k = 1; k < r.pts.size(); ++k) {
            const glm::dvec2 a = r.pts[k - 1], b = r.pts[k], ab = b - a;
            const double len2 = glm::dot(ab, ab);
            if (len2 < 1e-6) continue;
            const glm::dvec2 q = a + ab * std::clamp(glm::dot(p - a, ab) / len2, 0.0, 1.0);
            const double d = glm::length(p - q);
            if (d >= bestD) continue;
            const glm::dvec2 side = glm::normalize(glm::dvec2(-ab.y, ab.x)) * (glm::dot(p - q, glm::dvec2(-ab.y, ab.x)) >= 0.0 ? 1.0 : -1.0);
            const glm::dvec2 w = q + side * (r.width * 0.5 + r.sidewalk * 0.5);
            if (clear(w)) best = w, bestD = d, along = glm::normalize(ab);
        }
    }
    if (glm::dot(along, along) > 0.0) {
        const glm::dvec2 look(std::sin(yaw), -std::cos(yaw));
        if (glm::dot(along, look) < 0.0) along = -along;
        yaw = float(std::atan2(along.x, -along.y));
    }
    return best;
}

void Play::spawn(glm::dvec2 xz, float yaw) {
    spawnPending_ = true;
    spawnAt_ = xz;
    spawnYaw_ = yaw;
    spawnFloor_.reset();
}

bool Play::spawnAtStation(int station) {
    const town::Railway& rail = plan_.railway();
    if (station < 0 || std::size_t(station) >= rail.stations.size()) return false;
    const auto& stop = rail.stations[std::size_t(station)];
    const auto platform = rail.platform(stop, stop.side);
    const glm::dvec2 along = rail.dir(stop.s);
    spawn({platform.arrival.x, platform.arrival.z}, float(std::atan2(along.x, -along.y)));
    spawnFloor_ = float(platform.arrival.y);
    return true;
}

bool Play::loaded(glm::dvec2 at) const {
    const auto it = cells_.find(key(grid::cellAt(at.x, at.y)));
    return it != cells_.end() && it->second.loaded;
}

void Play::streamColliders(glm::dvec2 at, bool submit) {
    {
        std::lock_guard lock(doneMutex_);
        for (gen::CellColliders& c : done_) {
            const auto it = cells_.find(key(c.cell));
            if (it == cells_.end() || it->second.loaded) continue;  // dropped meanwhile
            it->second.bodies = world_.addStatic(c, &it->second.buildingBodies);
            it->second.buildings = std::move(c.buildings);
            it->second.loaded = true;
            cars_.addCell(c);
            fences_.add(c.cell, c.panels);
            bushes_.add(c.cell, c.bushes);
        }
        done_.clear();
    }
    const grid::CellCoord centre = grid::cellAt(at.x, at.y);
    workers_.setFocus(at);
    for (int dz = -kColliderRing; dz <= kColliderRing; ++dz)
        for (int dx = -kColliderRing; dx <= kColliderRing; ++dx) {
            const grid::CellCoord c{centre.x + dx, centre.z + dz};
            if (!submit || !plan_.bounds().contains(c) || cells_.contains(key(c))) continue;
            cells_[key(c)] = Cell{c, false, {}, {}, {}};
            workers_.submit(key(c), grid::cellOrigin(c) + grid::kCellSize * 0.5, [this, c] {
                gen::CellColliders colliders = gen::cellColliders(plan_, c);
                std::lock_guard lock(doneMutex_);
                done_.push_back(std::move(colliders));
            });
        }
    std::erase_if(cells_, [&](auto& entry) {
        const grid::CellCoord c = entry.second.cell;
        if (std::max(std::abs(c.x - centre.x), std::abs(c.z - centre.z)) <= kDropRing) return false;
        workers_.cancel(entry.first);
        if (interior_ && interior_->cell == c) closeInterior();
        world_.remove(entry.second.bodies);
        cars_.dropCell(c);
        fences_.remove(c);
        bushes_.remove(c);
        return true;
    });
}

void Play::update(const phys::PlayerInput& input, glm::vec2 look, float dt, Camera& camera) {
    phys::PlayerInput in = input;
    if (down()) in = {}, aiming_ = false;
    if (aiming_ || firstPerson()) in.face = true, in.faceYaw = camera.yaw;  // first person: facing the view
    const phys::Vehicle* car = cars_.driven();
    const phys::Aircraft* plane = planes_.flown();
    const phys::Boat* boat = boats_.driven();
    time_ += dt; updateHealth(dt); updateWeapons(dt); updateInterior(in);
    trains_.update(time_);
    if (riding_ >= 0 && player_) player_->teleport(trains_.door(riding_));  // carried along (hidden)
    const glm::vec3 focus = boat ? boat->position() : plane ? plane->position() : car ? car->position() : player_ ? player_->feet() : glm::vec3(0.0f);
    // A spawn (Tab back from flying) loads the colliders where the player is going. High up in
    // a plane none are needed (its gear finds the island's ground anyway).
    const glm::dvec3 position = boat ? boat->precisePosition() : player_ && !car && !plane ? player_->position() : glm::dvec3(focus);
    const glm::dvec2 at = player_ && !spawnPending_ ? glm::dvec2(position.x, position.z) : spawnAt_;
    const float water = waterTime_.value_or(float(time_));
    boats_.stream(at, water);
    streamColliders(at, !plane || plane->altitude() < 150.0f);
    if (spawnPending_ && loaded(spawnAt_)) {
        // Drop onto whatever is highest there (ground, road or roof).
        const double x = spawnAt_.x, z = spawnAt_.y;
        const float ground = float(plan_.island().ground(spawnAt_));
        world_.step();  // the broad phase sees the new bodies
        const float floor = spawnFloor_ ? world_.groundBelow(x, z, *spawnFloor_ + 0.6f, *spawnFloor_ - 0.1f)
                                        : world_.groundBelow(x, z, ground + 200.0f, ground - 5.0f);
        const glm::dvec3 feet(x, floor + 0.05f, z);
        if (cars_.driving()) cars_.leave();  // the car stays where it was
        clearBoarding();
        planes_.abandon();
        boats_.abandon();
        boat = nullptr;
        riding_ = -1;
        doll_.reset();
        getUp_ = 0.0f;
        if (player_) player_->teleport(feet);
        else player_ = std::make_unique<phys::Player>(world_, feet);
        player_->face(spawnYaw_);
        follow_ = FollowCamera{};
        followOrigin_ = {x, 0.0, z};
        follow_.snap(glm::vec3(feet - followOrigin_), spawnYaw_);
        spawnPending_ = false;
        if (health_ <= 0.0f) health_ = 1.0f, fadeIn_ = 1.0f;
        settledSteps_ = 0;
        populationBoost_ = 2.0f;
    }
    if (!player_) return;

    // Hold the player still while the ground under it is not in yet (not a plane: it may outrun
    // the colliders).
    planes_.update(focus, [&](glm::dvec2 p) { return loaded(p); });
    if (loaded(at) || plane) {
        if (loaded(at)) updateGraphs(at);
        std::vector<traffic::Obstacle> others;
        cars_.obstacles(others);
        if (!car && !plane && !boat) others.push_back({{focus.x, focus.z}, {0.0f, 1.0f}, glm::vec2(0.0f), 0.4f, 0.4f, focus.y});
        if (crowd_) crowd_->obstacles(others);  // drivers stop for people on the road
        const auto isLoaded = [this](glm::dvec2 p) { return loaded(p); };
        traffic_.setHostileChase(health_ > 0.0f); traffic_.update(focus, isLoaded, others, dt, true);
        std::vector<traffic::Obstacle> moving;
        cars_.obstacles(moving);
        traffic_.obstacles(moving);
        if (!car && !plane && !boat && riding_ < 0 && !down()) {
            hitByCar(moving);
            if (const auto v = trains_.hit(player_->feet() + glm::vec3(0.0f, 0.9f, 0.0f), 0.3f)) {  // a train
                const float speed = glm::length(*v);
                knockPlayer(*v * (std::min(speed, 25.0f) / std::max(speed, 1.0f)) + glm::vec3(0.0f, 4.0f, 0.0f));
            }
        }
        pushBushes(moving, car, dt);
        if (crowd_) {
            const glm::vec2 aim = aiming_ ? glm::vec2(std::sin(camera.yaw), -std::cos(camera.yaw)) : glm::vec2(0.0f);
            updateCrowd(focus, aim, moving, dt);
        }
        const int steps = world_.due(dt);
        cars_.drive(boarding() ? phys::DriveInput{.handbrake = true, .brake = true} : drive_, dt);
        traffic_.drive(dt);
        planes_.fly(dt);
        for (int i = 0; i < steps; ++i) {
            boats_.step(drive_, water);
            if (!car && !plane && !boat && riding_ < 0 && !doll_) stepPlayer(in);
            world_.step();
            cars_.afterStep();
            traffic_.afterStep();
            planes_.afterStep();
            boats_.afterStep(water);
            if (boat) player_->teleport(boat->precisePosition());
            settledSteps_ = car || plane || boat || riding_ >= 0 || player_->onGround() ? settledSteps_ + 1 : 0;
        }
        if (const auto crash = planes_.takeCrash()) {  // the pilot thrown clear, the wreck burning
            player_->teleport(crash->first + glm::vec3(0.0f, 2.0f, 0.0f));
            knockPlayer(crash->second * 0.25f + glm::vec3(0.0f, 4.0f, 0.0f));
            blasts_.push_back(crash->first);
        }
        kicks_.apply(world_, dt);
        cars_.hurt(kicks_.crashes(), dt);
        std::vector<fx::Source> fires;
        cars_.fires(fires);
        traffic_.fires(fires);
        planes_.fires(fires);
        if (crowd_) crowd_->fires(fires);
        updateFireDamage(fires, dt); particles_.update(fires, kWind, dt);
        explosions();
        updateBoarding(dt);
        updateDoll(dt);
        fences_.update(focus);
        focus_ = focus;
    }
    cars_.update(focus);
    car = driving() ? cars_.driven() : nullptr;
    // Other cars block the camera too. The driven one cannot get in front of it: the focus is
    // over its roof and the camera may not look up past level, so it stays above.
    const JPH::BodyID own = cars_.driving() ? cars_.driven()->id() : plane ? plane->id() : boat ? boat->id() : JPH::BodyID();
    const glm::dvec3 walkPose = boat ? boat->precisePosition(world_.alpha()) : player_->drawnPosition(world_.alpha());
    const auto cell = grid::cellOrigin(grid::cellAt(walkPose.x, walkPose.z));
    const bool walking = !car && !plane && !boat && !doll_ && !boarding() && !riding();
    const glm::dvec3 localOrigin = walking || boat ? glm::dvec3(cell.x, 0.0, cell.y) : glm::dvec3(0);
    const glm::vec3 shift(followOrigin_ - localOrigin);
    follow_.focus += shift;
    if (carCam_.roadside) *carCam_.roadside += shift;
    followOrigin_ = localOrigin;
    const auto cast = [this, own](glm::vec3 from, glm::vec3 dir, float maxDist) {
        return world_.sphereCast(glm::dvec3(from) + followOrigin_, dir, maxDist, FollowCamera::kRadius, true, own);
    };
    follow_.maxPitch = car ? 0.0f : FollowCamera::kMaxPitch;
    follow_.aiming = aiming_;
    follow_.manual = firstPerson();
    follow_.range = boat ? (boat->kind() == gen::BoatKind::Sail ? 19.0f : 13.0f) : car ? kCarRange : FollowCamera::kDistance;
    follow_.height = boat ? 2.5f : car ? car->spec().half.y * 2.0f + kCarHeight : FollowCamera::kFocusHeight;
    if (car) follow_.update(glm::vec3(car->body(world_.alpha())[3]), car->velocity(), car->heading(), look, dt, cast);
    else if (boat) follow_.update(glm::vec3(walkPose - localOrigin), boat->velocity(), boat->heading(), look, dt, cast);
    else if (doll_) follow_.update(doll_->hips() - glm::vec3(0.0f, 0.5f, 0.0f), glm::vec3(0.0f), player_->yaw(), look, dt, cast);
    else if (boarding()) {
        const glm::mat4 body = cars_.driven()->body(world_.alpha());
        const boarding::Person p = board_->player();
        const glm::vec3 f = glm::mat3(body) * glm::vec3(-std::sin(p.yaw), 0.0f, -std::cos(p.yaw));
        follow_.update(drawnFeet(), glm::vec3(0.0f), std::atan2(f.x, -f.z), look, dt, cast);
    } else follow_.update(walking ? glm::vec3(walkPose - followOrigin_) : drawnFeet(),
                          player_->velocity(), player_->yaw(), look, dt, cast);
    if (animator_) {
        const glm::vec3 v = player_->velocity();
        anim::MotionInput m;
        m.speed = glm::length(glm::vec2(v.x, v.z));
        m.verticalSpeed = v.y;
        m.onGround = player_->onGround();
        m.turnRate = dt > 0.0f ? FollowCamera::wrap(player_->yaw() - lastYaw_) / dt : 0.0f;
        m.weaponKick = inventory_.kick(), m.weaponSlash = inventory_.slash();
        m.weaponHeavy = weapons::spec(inventory_.selected()).heavy;
        m.arms = aiming_ ? anim::Arms::Aiming : equipped_ ? anim::Arms::Equipped : anim::Arms::Holstered;
        if (getUp_ > 0.0f) m.act = upFront_ ? anim::Act::GetUpFront : anim::Act::GetUp, m.speed = 0.0f;
        getUp_ = std::max(getUp_ - dt, 0.0f);
        if (board_) {
            const boarding::Person p = boardPose(cars_.driven()->body(world_.alpha()));
            m = {.speed = p.speed, .act = p.act, .phase = p.phase, .steer = cars_.driven()->steering()};
        }
        animator_->update(m, dt);
    }
    lastYaw_ = player_->yaw();
    camera.place(followOrigin_ + glm::dvec3(follow_.eye()));
    camera.yaw = follow_.yaw;
    camera.pitch = follow_.pitch + (aiming_ ? inventory_.kick() * 0.25f : 0.0f);
    if (firstPerson()) camera.place(walkPose + glm::dvec3(std::sin(follow_.yaw) * 0.12f, kEyeHeight, -std::cos(follow_.yaw) * 0.12f));
    vehicleCamera(look, dt, cast, camera);
}

// Keys 5-8 in whatever is driven, flown or ridden; 7 (Behind) leaves each its own chase camera.
void Play::vehicleCamera(glm::vec2 look, float dt, const CarCamera::Cast& cast, Camera& camera) {
    const float alpha = world_.alpha();
    glm::mat4 body(1.0f);
    glm::vec3 half(0.0f), velocity(0.0f);
    std::optional<glm::vec3> eye;
    if (boarding()) return;
    if (const phys::Vehicle* car = cars_.driven()) {
        body = car->body(alpha), half = car->spec().half, velocity = car->velocity(), eye = gen::carEye(cars_.drivenModel());
    } else if (const phys::Aircraft* plane = planes_.flown()) {
        const gen::CraftSpec& s = plane->spec();
        body = plane->body(alpha), half = s.hullHalf, velocity = plane->velocity(), eye = s.eye;
    } else if (const phys::Boat* boat = boats_.driven()) {
        const auto size = gen::boatSize(boat->kind());
        body = boat->body(alpha), half = {size.beam * 0.5f, 0.9f, size.length * 0.5f}, velocity = boat->velocity();
        body[3] = glm::vec4(glm::vec3(boat->precisePosition(alpha) - followOrigin_), 1.0f);
        eye = glm::vec3(0, 1.65f, -0.5f);
    } else if (riding_ >= 0) {
        const Trains::Train& t = trains_.trains()[std::size_t(riding_)];
        const Trains::Pose p = trains_.car(t, 0);
        body = glm::mat4(p.rot), body[3] = glm::vec4(glm::vec3(p.pos), 1.0f);
        half = {gen::kCarHalfWidth, 2.05f, gen::kCarLength * 0.5f};
        velocity = p.rot[2] * float(std::abs(t.speed));
        eye = glm::vec3(0.5f, 3.0f, gen::kCarLength * 0.5f - 3.5f);  // the cab
    } else {
        carCam_.roadside.reset();
        return;
    }
    if (carCam_.view == CarCamera::View::Behind) {
        if (planes_.flying()) planes_.camera(alpha, look, dt, camera);
        if (riding_ >= 0) trainCamera(look, dt, camera);
        return;
    }
    carCam_.update(body, half, velocity, look, dt, cast, eye);
    camera.place(followOrigin_ + glm::dvec3(carCam_.pos)); camera.yaw = carCam_.yaw; camera.pitch = carCam_.pitch;
}

bool Play::board(float reach) {
    if (!player_ || down() || riding_ >= 0) return false;
    const auto door = trains_.doorNear(player_->feet(), reach);
    if (door) riding_ = door->first, rideLook_ = glm::vec2(0.0f);
    return door.has_value();
}

// Riding: behind and above the leading car, the mouse swinging round it (easing back).
void Play::trainCamera(glm::vec2 look, float dt, Camera& camera) {
    const Trains::Pose p = trains_.car(trains_.trains()[std::size_t(riding_)], 0);
    const glm::vec3 fwd = p.rot[2];
    rideLook_ += look * Camera::kMouseSensitivity;
    rideLook_.y = std::clamp(rideLook_.y, -0.5f, 1.0f);
    if (look == glm::vec2(0.0f)) rideLook_ *= 1.0f - std::min(1.0f, 0.5f * dt);
    const float yaw = std::atan2(fwd.x, -fwd.z) + rideLook_.x, pitch = -0.22f - rideLook_.y;
    const glm::vec3 dir(std::sin(yaw) * std::cos(pitch), std::sin(pitch), -std::cos(yaw) * std::cos(pitch));
    camera.pos = glm::vec3(p.pos) + glm::vec3(0.0f, 3.0f, 0.0f) - dir * 38.0f;
    camera.yaw = yaw, camera.pitch = pitch;
}

float Play::speed() const {
    if (const phys::Vehicle* car = cars_.driven()) return glm::length(car->velocity());
    if (const phys::Aircraft* plane = planes_.flown()) return glm::length(plane->velocity());
    if (const phys::Boat* boat = boats_.driven()) return glm::length(boat->velocity());
    if (riding_ >= 0) return float(std::abs(trains_.trains()[std::size_t(riding_)].speed));
    return player_ ? glm::length(player_->velocity()) : 0.0f;
}

bool Play::settled() const {
    if (!player_ || spawnPending_ || settledSteps_ < 30) return false;
    for (const auto& [k, c] : cells_)
        if (!c.loaded) return false;
    return true;
}

bool Play::body(glm::dvec3& feet, std::vector<glm::mat4>& joints) const {
    if (!player_ || !animator_ || planes_.flying() || riding_ >= 0 || firstPerson()) return false;
    joints.clear();
    if (boating()) return boatHelm(feet, joints);
    if (board_) {
        if (driving() && carCam_.view == CarCamera::View::FirstPerson) return false;
        const auto& car = *cars_.driven();
        const glm::mat4 frame = car.body(world_.alpha());
        if (driving() || board_->stage() == boarding::Stage::OpenOut) {
            atWheel(cars_.drivenModel(), car.steering(), 0, frame, feet, joints);
        } else {
            std::vector<glm::mat4> pose;
            animator_->skin(0.0f, pose);
            inCar(frame, boardPose(frame), pose, feet, joints);
        }
        return true;
    }
    if (doll_) {  // from the parts, relative to the hips
        std::vector<glm::mat4> nodes;
        doll_->nodes(nodes);
        const glm::vec3 o = doll_->hips();
        const glm::mat4 back = glm::translate(glm::mat4(1.0f), -o);
        for (const anim::Joint& j : people_->rig(0).joints) joints.push_back(back * nodes[std::size_t(j.node)] * j.inverseBind);
        joints.push_back(glm::mat4(0.0f));
        feet = glm::dvec3(o);
        return true;
    }
    feet = player_->drawnPosition(world_.alpha());
    animator_->skin(player_->yaw(), joints);
    return true;
}

glm::vec3 Play::drawnFeet() const {
    if (board_) {
        const glm::mat4 body = cars_.driven()->body(world_.alpha());
        return glm::vec3(body * glm::vec4(boardPose(body).at, 1.0f));
    }
    return player_ ? player_->drawnFeet(world_.alpha()) : glm::vec3(0.0f);
}
