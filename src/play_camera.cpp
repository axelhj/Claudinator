#include "play.hpp"
#include "boarding_view.hpp"
#include "gen/motorcycle_pose.hpp"

void Play::updateCamera(glm::vec2 look,float dt,Camera& camera) {
    const auto* plane=planes_.flown();
    const auto* boat=boats_.driven();
    const auto* car = driving() ? cars_.driven() : nullptr;
    const JPH::BodyID own = cars_.driving() ? cars_.driven()->id() : plane ? plane->id() : boat ? boat->id() : JPH::BodyID();
    const glm::dvec3 walkPose = boat ? boat->precisePosition(world_.alpha()) : plane ? plane->precisePosition(world_.alpha()) : player_->drawnPosition(world_.alpha());
    const auto cameraTarget = cars_.driving() ? cars_.driven()->precisePosition(world_.alpha()) : walkPose;
    const auto cell = grid::cellOrigin(grid::cellAt(cameraTarget.x, cameraTarget.z));
    // Retain a nearby origin through boarding. At remote stops, adding
    // centimetre-sized focus changes to world coordinates loses whole frames.
    const glm::dvec3 localOrigin(cell.x,0.,cell.y);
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
    follow_.range = boat ? (boat->kind() == gen::BoatKind::Sail ? 19.0f : 13.0f) : car ? carCam_.range() : FollowCamera::kDistance;
    follow_.height = boat ? 2.5f : car ? car->spec().half.y * 2.0f + kCarHeight : FollowCamera::kFocusHeight;
    if (descent_.active()) {
        if (follow_.manual) follow_.yaw+=FollowCamera::wrap(player_->yaw()-lastYaw_);
        const float spread=descent_.harness();
        follow_.height=1.05f+2.55f*spread;
        follow_.range=5.8f+5.9f*spread;
        const auto local=glm::vec3(walkPose-localOrigin);
        // Keep the pilot in frame at jet speeds. A camera following the
        // old velocity can overtake them as soon as the canopy catches.
        follow_.focus=local+glm::vec3(0,follow_.height,0);
        follow_.update(local,{},player_->yaw(),look,dt,cast);
        if (!follow_.manual && follow_.sinceLook>.5f) {
            follow_.yaw+=FollowCamera::wrap(player_->yaw()-follow_.yaw)*FollowCamera::ease(5.f,dt);
            const float dive=descent_.suspended() ? descent_.canopyDive() : descent_.tuck();
            follow_.pitch+=(FollowCamera::kPitch-.72f*dive-follow_.pitch)*FollowCamera::ease(2.f,dt);
        }
        follow_.distance=std::min(cast(follow_.focus,-follow_.forward(),follow_.range),
                                  follow_.distance+(follow_.range-follow_.distance)*FollowCamera::ease(6.f,dt));
    } else if (swimming()) {
        follow_.height=phys::Player::kSwimDepth+.12f;
        const auto v=player_->velocity();
        follow_.range=3.3f+.36f*std::min(3.f,glm::length(glm::vec2(v.x,v.z)));
        follow_.update(glm::vec3(walkPose-localOrigin),player_->velocity(),player_->yaw(),look,dt,cast);
    } else if (car) follow_.update(glm::vec3(cameraTarget - localOrigin), car->velocity(), car->heading(), look, dt, cast);
    else if (boat) follow_.update(glm::vec3(walkPose - localOrigin), boat->velocity(), boat->heading(), look, dt, cast);
    else if (plane) follow_.focus = glm::vec3(walkPose - localOrigin);
    else if (doll_) follow_.update(glm::vec3(doll_->preciseHips() - localOrigin) - glm::vec3(0.0f, 0.5f, 0.0f), glm::vec3(0.0f), player_->yaw(), look, dt, cast);
    else if (boarding()) {
        const auto& vehicle=*cars_.driven();
        const auto body=vehicle.body(world_.alpha(),localOrigin);
        const auto p=boardPose(body);
        if (gen::isBike(vehicle.spec().model) && boardingStarted_) {
            boarding::followBike(follow_,p,body,vehicle.spec().half.y*2.f+kCarHeight,carCam_.range(),look,dt,cast);
        } else {
            const auto f=glm::mat3(body)*glm::vec3(-std::sin(p.yaw),0,-std::cos(p.yaw));
            follow_.update(glm::vec3(body*glm::vec4(p.at,1)),{},std::atan2(f.x,-f.z),look,dt,cast);
        }
    } else follow_.update(glm::vec3(walkPose - followOrigin_),
                          player_->velocity(), player_->yaw(), look, dt, cast);
    camera.place(followOrigin_ + glm::dvec3(follow_.eye()));
    camera.yaw = follow_.yaw;
    camera.pitch = follow_.pitch + (aiming_ ? inventory_.kick() * 0.25f : 0.0f);
    if (firstPerson()) camera.place(walkPose + glm::dvec3(std::sin(follow_.yaw) * 0.12f, kEyeHeight, -std::cos(follow_.yaw) * 0.12f));
    if (swimming()) {
        auto eye=camera.precisePosition();
        eye.y=std::max(eye.y,walkPose.y+phys::Player::kSwimDepth+.22);
        camera.place(eye);
    }
    vehicleCamera(look, dt, cast, camera);
    if (!insideBuilding() && !trench()) camera.keepAboveGround(plan_.island());
}

void Play::vehicleCamera(glm::vec2 look, float dt, const CarCamera::Cast& cast, Camera& camera) {
    const float alpha = world_.alpha();
    glm::mat4 body(1.0f);
    glm::vec3 half(0.0f), velocity(0.0f);
    std::optional<glm::vec3> eye;
    glm::vec3 riderOffset(0.f);
    if (boarding()) return;
    const auto* plane = planes_.flown();
    if (const phys::Vehicle* car = cars_.driven()) {
        body = car->visualBody(alpha, followOrigin_), half = car->spec().half, velocity = car->velocity(), eye = gen::carEye(cars_.drivenModel());
        if (gen::isBike(car->spec().model)) {
            riderOffset=gen::bike::viewShift(car->spec().model,car->riderShift(alpha));
            if (car->wheelie()) riderOffset+=gen::bike::wheelieVisor(body);
        }
    } else if (plane) {
        const gen::CraftSpec& s = plane->spec();
        body = plane->body(alpha), half = s.hullHalf, velocity = plane->velocity(), eye = s.eye;
        body[3] = glm::vec4(glm::vec3(plane->precisePosition(alpha) - followOrigin_), 1.0f);
    } else if (const phys::Boat* boat = boats_.driven()) {
        const auto size = gen::boatSize(boat->kind());
        body = boat->body(alpha), half = {size.beam * 0.5f, 0.9f, size.length * 0.5f}, velocity = boat->velocity();
        body[3] = glm::vec4(glm::vec3(boat->precisePosition(alpha) - followOrigin_), 1.0f);
        eye = boat->kind() >= gen::BoatKind::Fishing ? gen::helm(boat->kind()) + glm::vec3(0,.69f,.12f) : glm::vec3(0, 1.65f, -0.5f);
    } else if (riding_ >= 0) {
        const Trains::Train& t = trains_.trains()[std::size_t(riding_)];
        const Trains::Pose p = trains_.car(t, 0);
        body = glm::mat4(p.rot), body[3] = glm::vec4(glm::vec3(p.pos-followOrigin_), 1.0f);
        half = {gen::kCarHalfWidth, 2.05f, gen::kCarLength * 0.5f};
        velocity = p.rot[2] * float(std::abs(t.speed));
        eye = glm::vec3(0.42f, 2.90f, t.line>=0 ? 10.24f : 5.85f);
    } else {
        carCam_.roadside.reset();
        return;
    }
    if (carCam_.behind()) {
        if (planes_.flying()) planes_.camera(alpha, look, dt, camera);
        if (riding_ >= 0) trainCamera(look, dt, camera);
        return;
    }
    if (plane && carCam_.view == CarCamera::View::Roadside) {
        const auto& spec = plane->spec();
        carCam_.updateFlyBy(body, spec.wingHalf.x, velocity, dt, cast);
        const auto at = followOrigin_ + glm::dvec3(carCam_.pos);
        const float floor = float(plan_.island().ground({at.x, at.z})) + 0.8f;
        if (carCam_.pos.y < floor) {
            carCam_.roadside->y = floor;
            carCam_.updateFlyBy(body, spec.wingHalf.x, velocity, 0.0f, cast);
        }
    } else {
        carCam_.update(body, half, velocity, look, dt, cast, eye, gen::isBike(cars_.drivenModel()), riderOffset);
    }
    camera.place(followOrigin_ + glm::dvec3(carCam_.pos)); camera.yaw = carCam_.yaw; camera.pitch = carCam_.pitch;
}

void Play::trainCamera(glm::vec2 look, float dt, Camera& camera) {
    const Trains::Pose p = trains_.car(trains_.trains()[std::size_t(riding_)], 0);
    const glm::vec3 fwd = p.rot[2];
    rideLook_ += look * Camera::kMouseSensitivity;
    rideLook_.y = std::clamp(rideLook_.y, -0.5f, 1.0f);
    if (look == glm::vec2(0.0f)) rideLook_ *= 1.0f - std::min(1.0f, 0.5f * dt);
    const float yaw = std::atan2(fwd.x, -fwd.z) + rideLook_.x, pitch = -0.22f - rideLook_.y;
    const glm::vec3 dir(std::sin(yaw) * std::cos(pitch), std::sin(pitch), -std::cos(yaw) * std::cos(pitch));
    camera.place(p.pos + glm::dvec3(0.,3.,0.)-glm::dvec3(dir)*38.);
    camera.yaw = yaw, camera.pitch = pitch;
}
