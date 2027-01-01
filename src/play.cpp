#include "play.hpp"
#include "road_surface.hpp"
#include "swimming.hpp"

#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>
#include <utility>

using grid::key;

Play::Play(const town::Plan& plan, const People* people)
    : plan_(plan), people_(people), traffic_(world_, plan.seed()) {
    if (plan.frame().streaming && plan.frame().home()) {
        starter_=weapons::starter(plan);
        if (starter_) {
            weapons::addStarterPickups(supplies_.pickups,*starter_);
            for (const auto& table:starter_->tables) supplies_.tables.push_back(table);
        }
    }
    for (const auto& table : supplies_.tables) addWeaponTableCollider(table);
    if (people) animator_.emplace(people->rig(0)), crowd_.emplace(*people, world_, plan.seed());
    if (crowd_) crowd_->onInjury([this](std::uint64_t id,glm::dvec3 where,bool player) {
        duty_.record.incapacitated(id);
        if (player) offence(where,0,5000);
    });
    if (crowd_) crowd_->setBusy([&plan](glm::dvec2 p) { return crowd::footfall(plan, p); });
}

Play::~Play() {
    for (auto& [k, c] : cells_) workers_.cancel(k);
}

glm::dvec2 Play::onSidewalk(const town::Plan& plan, glm::dvec2 p, float& yaw) {
    const auto nearby = plan.roadsNear(p - 430.0, p + 430.0);
    const auto clear = [&](glm::dvec2 q) {                                              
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
    descent_={};
    mapArrival_ = false;
    climb_.reset(); spawnPending_ = true;
    debugLanding_ = false;
    spawnAt_ = xz;
    spawnYaw_ = yaw;
    spawnFloor_.reset();
    recovery_={};
}

bool Play::loaded(glm::dvec2 at) const {
    const auto it = cells_.find(key(grid::cellAt(at.x, at.y)));
    return it != cells_.end() && it->second.loaded;
}

void Play::streamColliders(glm::dvec2 at, bool debug) {
    {
        std::lock_guard lock(doneMutex_);
        for (gen::CellColliders& c : done_) {
            const auto it = cells_.find(key(c.cell));
            if (it == cells_.end() || it->second.loaded) continue;                      
            it->second.posts.swap(c.posts);
            it->second.ground.swap(c.triangles); rebuildGround(it->second);
            it->second.bodies = world_.addStatic(c, &it->second.buildingBodies);
            it->second.buildings = std::move(c.buildings);
            it->second.pads.bind(plan_,it->second.buildings);
            it->second.loaded = true;
            bushes_.add(c.cell,c.bushes);
            loadCombustibles(it->second,c);
            cars_.addCell(c);
            fences_.add(c.cell, c.panels, c.hedges, fires_.changes(c.cell));
        }
        done_.clear();
    }
    const grid::CellCoord centre = grid::cellAt(at.x, at.y);
    workers_.setFocus(at);
    for (int dz = -kColliderRing; dz <= kColliderRing; ++dz)
        for (int dx = -kColliderRing; dx <= kColliderRing; ++dx) {
            const grid::CellCoord c{centre.x + dx, centre.z + dz};
            if (!plan_.bounds().contains(c) || cells_.contains(key(c))) continue;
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
        const auto home = grid::cellAt(focus_.x, focus_.z);
        if (debug && player_ && std::max(std::abs(c.x - home.x), std::abs(c.z - home.z)) <= kColliderRing) return false;
        workers_.cancel(entry.first);
        if ((interior_ && interior_->cell == c) || (outsideRoom_ && outsideRoom_->cell == c)) closeInterior();
        fires_.unload(c);
        world_.remove(entry.second.surface);
        world_.remove(entry.second.bodies);
        world_.remove(entry.second.postBodies);
        entry.second.pads.clear(world_);
        cars_.dropCell(c);
        fences_.remove(c);
        bushes_.remove(c);
        return true;
    });
    for (auto& [id,cell]:cells_)
        cell.pads.update(world_,[this](const auto& site,int pad){ return patrolParked(site,pad); });
}

void Play::update(const phys::PlayerInput& input, glm::vec2 look, float dt, Camera& camera) {
    const bool placing=dt==0.f;
    if (mapArrival_ || (placing && spawnPending_)) {
        streamColliders(spawnAt_);
        updateGraphs(spawnAt_);
        if (!arrivalReady(spawnAt_)) return;
    }
    phys::PlayerInput in = input;
    if (down()) in = {}, aiming_ = false;
    if (aiming_ || firstPerson() || inventory_.punch() > 0) in.face = true, in.faceYaw = camera.yaw;
    const phys::Vehicle* car = cars_.driven();
    const phys::Aircraft* plane = planes_.flown();
    const phys::Boat* boat = boats_.driven();
    if (!placing) {
        if (player_ && !spawnPending_) duty_.record.advance(dt);
        time_ += dt; updateHealth(dt); updateWeapons(dt); updateInterior(in);
        trains_.update(time_);
    }
    if (riding_ >= 0 && player_) player_->teleport(trains_.door(riding_));                           
    glm::dvec3 position = boat ? boat->precisePosition() : plane ? plane->precisePosition()
                        : car ? car->precisePosition() : player_ ? player_->position() : glm::dvec3(0.0);
    const glm::dvec2 at = player_ && !spawnPending_ ? glm::dvec2(position.x, position.z) : spawnAt_;
    if (!placing) residents_.update(dt,position);
    const auto water = waterTime_.value_or(float(time_));
    boats_.stream(at, water);
    streamColliders(at);
    if (spawnPending_) updateGraphs(at);
    if (spawnPending_ && (debugLanding_ ? loaded(spawnAt_) : arrivalReady(spawnAt_))) {
        const double x = spawnAt_.x, z = spawnAt_.y;
        const float ground = float(plan_.island().ground(spawnAt_));
        if (!mapArrival_ && !placing) world_.step();
        const float top = spawnFloor_ ? *spawnFloor_ + 0.6f : ground + (mapArrival_ ? 1600.0f : 200.0f);
        const float bottom = spawnFloor_ ? *spawnFloor_ - 0.1f : ground - 5.0f;
        float floor = world_.groundBelow(x, z, top, bottom);

        if (floor == bottom)
            for (const auto offset : {glm::dvec2(.04, 0), {-.04, 0}, {0, .04}, {0, -.04}})
                floor = std::max(floor, world_.groundBelow(x + offset.x, z + offset.y, top, bottom));
        glm::dvec3 feet(x, floor + 0.05f, z);
        if (mapArrival_) {
            feet = moveToDestination(feet);
            mapArrival_ = false;
        } else {
            if (cars_.driving()) cars_.leave();
            planes_.abandon();
            boats_.abandon();
        }
        car = cars_.driven();
        plane = planes_.flown();
        boat = boats_.driven();
        clearBoarding();
        if (car) board_=boarding::Sequence::seated(cars_.drivenModel());
        riding_ = -1;
        carCam_.roadside.reset();
        doll_.reset();
        getUp_ = 0.0f;
        if (!plane && !car && !boat)
            if (const auto surface=phys::swimSurface(plan_.island(),{feet.x,feet.z},water))
                feet.y=std::max(feet.y,*surface-phys::Player::kSwimDepth);
        if (player_) player_->teleport(feet);
        else player_ = std::make_unique<phys::Player>(world_, feet);
        player_->face(spawnYaw_);
        position = feet;
        follow_ = FollowCamera{};
        followOrigin_ = {x, 0.0, z};
        follow_.snap(glm::vec3(feet - followOrigin_), spawnYaw_);
        spawnPending_ = false;
        if (health_ <= 0.0f) health_ = 1.0f, fadeIn_ = 1.0f;
        settledSteps_ = 0;
        populationBoost_ = 2.0f;
    }
    if (!player_) return;
    if (placing) {
        // Only settle the character against the new collision mesh. Neither
        // the physics world nor its clocks should run under a loading screen.
        if (!car && !plane && !boat) {
            const auto surface=phys::swimSurface(plan_.island(),at,water);
            player_->step({},phys::World::kStep,surface);
        }
        updateCamera({},0.f,camera);
        return;
    }

    glm::vec3 focus(position);
    planes_.update(position, [&](glm::dvec2 p) { return loaded(p); });
    const bool groundReady = loaded(at);
    if (groundReady || plane || !plan_.bounds().contains(grid::cellAt(at.x, at.y))) {
        if (groundReady || plane) updateGraphs(at);
        std::vector<traffic::Obstacle> others;
        cars_.obstacles(others);
        if (!car && !plane && !boat) others.push_back({{focus.x, focus.z}, {0.0f, 1.0f}, glm::vec2(0.0f), 0.4f, 0.4f, focus.y});
        patrols_.obstacles(others);
        if (crowd_) crowd_->obstacles(others);                                        
        const auto isLoaded = [this](glm::dvec2 p) { return loaded(p); };
        traffic_.setHostileChase(health_ > 0.0f); traffic_.update(focus, isLoaded, others, dt, true);
        std::vector<traffic::Obstacle> moving;
        cars_.obstacles(moving);
        traffic_.obstacles(moving);
        patrols_.update(position,moving,dt);
        patrols_.obstacles(moving);
        if (!car && !plane && !boat && riding_ < 0 && !down() && !descent_.active()) {
            hitByCar(moving);
            if (const auto v = trains_.hit(player_->feet() + glm::vec3(0.0f, 0.9f, 0.0f), 0.3f)) {            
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
        // Long frames can discard physics ticks. Advance air rounds by the
        // time their launching aircraft will actually travel this frame.
        if (steps) updateAirWeapons(steps * phys::World::kStep);
        auto carInput = boarding() ? phys::DriveInput{.handbrake = true, .brake = true} : drive_;
        if (car) {
            const auto p=car->precisePosition();
            const auto it=cells_.find(key(grid::cellAt(p.x,p.z)));
            auto cache=it==cells_.end() ? nullptr : &it->second.paving;
            if (driving() && !insideBuilding()) recovery_.update(plan_,*car,time_);
            carInput.asphalt=insideBuilding() || town::pavedForDriving(plan_,p,cache,
                carInput.burnout ? &carInput.bareGround : nullptr);
        }
        traffic_.drive(dt);
        planes_.fly(dt);
        for (int i = 0; i < steps; ++i) {
            if (car) breakGlass(car->precisePosition(),car->velocity(),{},0.f,car);
            cars_.drive(carInput, phys::World::kStep);
            boats_.step(drive_, water);
            if (!car && !plane && !boat && riding_ < 0 && !doll_) stepPlayer(in);
            world_.step();
            ++steps_;
            forces_.runOver(car ? car->id() : JPH::BodyID());
            cars_.afterStep(&particles_);
            traffic_.afterStep(&particles_);
            patrols_.afterStep(&particles_);
            planes_.afterStep(&fires_);
            boats_.afterStep(water.seconds);
            if (boat) player_->teleport(boat->precisePosition());
            settledSteps_ = car || plane || boat || riding_ >= 0 || player_->onGround() || swimming() || descent_.active() ? settledSteps_ + 1 : 0;
        }
        if (const auto crash = planes_.takeCrash()) {                                              
            focus = glm::vec3(*crash);
            if (const auto* lost=planes_.flown()) damageAircraft(*lost,1.);
            hurtPlayer(1.0f);
            igniteNear(*crash,6.f,true);
            particles_.burst(*crash);
            reportBlast(*crash,false);
        }
        kicks_.apply(world_, dt);
        crashCosts();
        cars_.hurt(kicks_.crashes(), dt);
        updateFires(dt);
        explosions();
        updateBoarding(dt,in.sprint);
        updateDoll(dt);
        fences_.update(focus);
        focus_ = focus;
    }
    cars_.update(focus);
    if (animator_) {
        const glm::vec3 v = player_->velocity();
        anim::MotionInput m;
        m.speed = glm::length(glm::vec2(v.x, v.z));
        m.verticalSpeed = v.y;
        m.onGround = player_->onGround();
        m.turnRate = dt > 0.0f ? FollowCamera::wrap(player_->yaw() - lastYaw_) / dt : 0.0f;
        m.weaponKick = inventory_.kick(), m.weaponSlash = inventory_.slash();
        m.weaponHeavy = weapons::spec(inventory_.selected()).heavy;
        if (inventory_.selected()==weapons::Id::Flare) m.weaponPitch=camera.pitch;
        m.weaponKnife = inventory_.selected() == weapons::Id::Knife;
        m.punch = inventory_.punch();
        m.arms = aiming_ ? anim::Arms::Aiming : equipped_ ? anim::Arms::Equipped : anim::Arms::Holstered;
        if (getUp_ > 0.0f) m.act = upFront_ ? anim::Act::GetUpFront : anim::Act::GetUp, m.speed = 0.0f;
        getUp_ = std::max(getUp_ - dt, 0.0f);
        if (board_) {
            const boarding::Person p = boardPose(cars_.driven()->body(world_.alpha()));
            m = {.speed = p.speed, .act = p.act, .phase = p.phase, .steer = cars_.driven()->steering()};
        }
        if (const auto* assault = carAssault(); assault && assault->driver)
            m = {.act = assault->driver->act, .phase = assault->driver->phase};
        animator_->update(m, dt);
    }
    updateCamera(look,dt,camera);
    lastYaw_ = player_->yaw();
}

bool Play::board(float reach) {
    if (!player_ || down() || riding_ >= 0) return false;
    const auto door = trains_.doorNear(player_->feet(), reach);
    if (door) riding_ = door->first, rideLook_ = glm::vec2(0.0f);
    return door.has_value();
}

float Play::speed() const {
    if (const phys::Vehicle* car = cars_.driven()) return glm::length(car->velocity());
    if (const phys::Aircraft* plane = planes_.flown()) return glm::length(plane->velocity());
    if (const phys::Boat* boat = boats_.driven()) return glm::length(boat->velocity());
    if (riding_ >= 0) return float(std::abs(trains_.trains()[std::size_t(riding_)].speed));
    return player_ ? glm::length(player_->velocity()) : 0.0f;
}

bool Play::controllable() const {
    if (!player_ || spawnPending_) return false;
    if (driving() || flying() || boating() || swimming() || descent_.active()) return true;
    if (!player_->onGround()) return false;
    const auto feet = player_->position();
    const glm::dvec2 p(feet.x, feet.z);
    for (double z : {-12.0, 12.0})
        for (double x : {-12.0, 12.0})
            if (plan_.bounds().contains(grid::cellAt(p.x + x, p.y + z)) && !loaded(p + glm::dvec2(x, z))) return false;
    return loaded(p);
}

bool Play::settled() const {
    if (!player_ || spawnPending_ || settledSteps_ < 30) return false;
    for (const auto& [k, c] : cells_)
        if (!c.loaded) return false;
    return true;
}

void Play::cameraKey(CarCamera::View v) {
    if (unmounted()) footFirstPerson_ = v == CarCamera::View::FirstPerson;
    else if (cars_.driving() || flying() || boating() || riding()) carCam_.press(v, driving());
}

bool Play::cameraInCabin() const {
    return vehicleView() == CarCamera::View::FirstPerson &&
           (flying() || riding() || (driving() && !gen::isBike(cars_.drivenModel()) &&
            !gen::openSeat(cars_.drivenModel()) && cars_.drivenModel()!=gen::Model::Roadster));
}

void Play::inheritCameraModes(const Play& from) {
    footFirstPerson_ = from.footFirstPerson_;
    carCam_.select(from.vehicleView());
}

glm::vec3 Play::airVelocity() const {
    if (const auto* a=plane()) return a->velocity();
    return descent_.active() && player_ ? player_->velocity() : glm::vec3(0.f);
}

void Play::boats(glm::dvec3 eye, float seconds, std::vector<BoatDraw>& out) const {
    boats_.draws(eye, world_.alpha(), waterTime_.value_or(seconds), out, carCam_.view == CarCamera::View::FirstPerson);
}

const Trains& Play::trains() const { return trains_; }
void Play::trains(glm::dvec3 near, std::vector<TrainDraw>& out) const {
    trains_.draws(near, 3000.0, out, carCam_.view == CarCamera::View::FirstPerson ? riding_ : -1);
}

void Play::spectatorPlanes(glm::dvec3 eye,std::vector<AircraftDraw>& out) const {
    planes_.spectator(world_.alpha(),eye,out);
    patrolAircraft(eye,out);
}

void Play::fences(std::vector<phys::FenceDraw>& out, std::vector<phys::FenceHole>& holes) const {
    fences_.draws(focus_, out, holes);
}
