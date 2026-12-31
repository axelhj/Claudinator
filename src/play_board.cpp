#include "play.hpp"
#include "anim/mount.hpp"
#include "parachute_draw.hpp"

#include "gen/car.hpp"
#include "gen/car_driver.hpp"

#include <glm/gtc/quaternion.hpp>

#include <glm/gtc/matrix_transform.hpp>

#include <cmath>

const crowd::CarInteraction* Play::carAssault() const {
    if (!driving() || !crowd_ || boarding() || glm::length(cars_.driven()->velocity()) > 1.0f) return nullptr;
    const auto& assault = crowd_->carInteraction();
    return assault && assault->target.id == cars_.drivenId() ? &*assault : nullptr;
}

// --mission starts with a seated driver once the requested street has
// streamed in. Accepting a job during play never replaces the player's ride.
void Play::seatDriver(bool taxi) {
    if (!onFoot()) return;
    const auto model = taxi ? gen::Model::Taxi : gen::Model::Sedan;
    const auto paint = taxi ? gen::kTaxiPaint : glm::vec3(.09f,.23f,.58f);
    const auto at = player_->position() + glm::dvec3(0.,.05,0.);
    auto car = std::make_unique<phys::Vehicle>(world_,gen::carSpec(model,paint),at,glm::pi<float>()-spawnYaw_);
    cars_.adopt(std::move(car),model,paint);
    rememberVehicle();
    clearBoarding();
    board_ = boarding::Sequence::seated(model);
    aiming_ = false;
}

bool Play::toggleCar(float reach) {
    const bool exitWreck = flying() && planes_.flown()->crashed();
    if (!player_ || (down() && !exitWreck) || boarding()) return false;
    if (descent_.active()) { descent_.pull(player_->position()); return true; }
    if (riding_ >= 0) {
        const auto& train = trains_.trains()[std::size_t(riding_)];
        glm::vec3 feet = trains_.door(riding_) + glm::vec3(0.0f, 0.05f, 0.0f);
        glm::vec3 velocity(0.0f);
        if (train.stopped < 0) {
            const auto pose = trains_.car(train, 0);
            feet += pose.rot[0] * std::copysign(0.9f, glm::dot(feet - glm::vec3(pose.pos), pose.rot[0]));
            velocity = pose.rot[2] * float(std::abs(train.speed));
        }
        player_->teleport(feet, velocity);
        riding_ = -1;
        return true;
    }
    if (boating()) {
        const glm::vec3 velocity = boats_.driven()->velocity();
        const auto feet = boats_.leave();
        if (feet) player_->teleport(*feet, velocity);
        return feet.has_value();
    }
    auto feetAtWater=player_->position();
    if (swimming()) feetAtWater.y+=phys::Player::kSwimDepth;
    if (!cars_.driving() && !planes_.flying() && boats_.enter(feetAtWater, waterTime_.value_or(float(time_)))) {
        rememberVehicle();
        aiming_ = false;
        return true;
    }
    if (!cars_.driving() && !planes_.flying() && board(4.0f)) return true;
    if (planes_.flying()) {
        const auto& plane=*planes_.flown();
        const auto feet = planes_.leave();
        if (feet && !plane.crashed() && !plane.onGround() && plane.altitude()>.8f &&
            (plane.craft()==gen::Craft::Jet || plane.craft()==gen::Craft::Fighter))
            eject(plane,*feet);
        else if (feet) player_->teleport(*feet + glm::dvec3(0.0, 0.05, 0.0),plane.velocity());
        return feet.has_value();
    }
    if (!cars_.driving() && planes_.enter(player_->position())) {
        rememberVehicle();
        if (gen::armed(planes_.flown()->craft())) outfit_=People::kPilot;
        return true;
    }
    if (const auto to = cars_.driving() ? std::nullopt : planes_.lift(player_->feet())) {                            
        player_->teleport(*to + glm::vec3(0.0f, 0.05f, 0.0f));
        return true;
    }
    if (cars_.driving()) {
        const auto& car = *cars_.driven();
        const glm::vec3 velocity = car.velocity();
        if (glm::length(velocity) >= 1.0f || gen::isBike(cars_.drivenModel()) || gen::openSeat(cars_.drivenModel())) {
            const glm::mat4 body = car.body(1.0f);
            const glm::vec3 feet(body * glm::vec4(car.spec().half.x + 0.8f, 0.35f, 0.4f, 1.0f));
            cars_.leave();
            clearBoarding();
            player_->teleport(feet, velocity);
            return true;
        }
        boardingStarted_ = false;
        board_ = boarding::Sequence::out(cars_.drivenModel());
        return true;
    }

    const bool fromEyes=firstPerson();
    if (!cars_.enter(player_->feet(), reach)) {
        auto taken = traffic_.takeCar(player_->feet(), reach);
        if (!taken) return false;
        if (taken->occupied) offence(player_->position(),0,2500);
        jacked_ = !taken->occupied ? -1 : gen::isBike(taken->model) ? People::rider(taken->id) : driverLook(taken->id);
        if (people_ && jacked_>=0 && !gen::isBike(taken->model)) {
            jackedAnim_.emplace(people_->rig(jacked_));
            jackedAnim_->update({.act = anim::Act::Sit}, 0.15f);
        }
        cars_.adopt(std::move(taken->vehicle), taken->model, taken->paint);
    }
    rememberVehicle();
    const glm::mat4 body = cars_.driven()->body(1.0f);
    if (gen::openSeat(cars_.drivenModel())) {
        if (jacked_ >= 0 && crowd_) {
            const glm::vec3 dir(body[0]);
            const auto at = glm::vec3(body[3]) + dir * 1.3f;
            const float floor = world_.groundBelow(at.x, at.z, at.y + .5f, at.y - 2.f);
            crowd_->stepOut({at.x, floor, at.z}, std::atan2(dir.x, -dir.z), jacked_);
        }
        clearBoarding();
        board_ = boarding::Sequence::seated(cars_.drivenModel());
        aiming_ = false;
        return true;
    }
    if (fromEyes && gen::isBike(cars_.drivenModel())) {
        follow_.distance=0.f;
        follow_.focus=glm::vec3(player_->drawnPosition(world_.alpha())-followOrigin_)+
                      glm::vec3(.12f*std::sin(follow_.yaw),kEyeHeight,-.12f*std::cos(follow_.yaw));
    }
    const auto relative=glm::vec3(player_->position()-cars_.driven()->precisePosition());
    const auto local=glm::transpose(glm::mat3(body))*relative;
    board_ = boarding::Sequence::in(cars_.drivenModel(), local, jacked_ >= 0);
    aiming_ = false;
    return true;
}

void Play::clearBoarding() {
    board_.reset();
    boardingStarted_ = false;
    jackedAnim_.reset();
    jacked_ = -1;
}

void Play::updateBoarding(float dt, bool sprint) {
    if (!board_) return;
    const phys::Vehicle& car = *cars_.driven();
    const glm::mat4 body = car.body(world_.alpha());
                                                                           
    if (!board_->seated() && !boardingStarted_) {
        if (glm::length(car.velocity()) >= 1.0f) return;
        boardingStarted_ = true;
        if (board_->stage() != boarding::Stage::OpenOut) {
            const auto relative=glm::vec3(player_->position()-car.precisePosition(world_.alpha()));
            const auto local=glm::transpose(glm::mat3(body))*relative;
            board_ = boarding::Sequence::in(cars_.drivenModel(), local, jacked_ >= 0);
        }
    }
    const bool bike=gen::isBike(car.spec().model);
    board_->update(dt,sprint);
    if (bike && (board_->stage()==boarding::Stage::In || board_->seated()))
        outfit_=car.spec().model==gen::Model::CruiserBike ? People::kLeather : People::kJacket;
    if (const auto p = board_->takeDriverOut()) {
        if (bike && crowd_) {
            auto pose=anim::mount::nodes(car.spec().model,people_->look(jacked_).build,1.f,1.f);
            crowd_->throwRider(jacked_,body,std::move(pose),car.velocity());
        } else if (crowd_) {
            const glm::vec3 at(body * glm::vec4(p->at, 1.0f));
            const glm::vec3 dir = glm::vec3(body[0]);
            const float floor = world_.groundBelow(at.x, at.z, at.y + 0.5f, at.y - 2.0f);
            crowd_->stepOut({at.x, floor, at.z}, std::atan2(dir.x, -dir.z), jacked_);
        }
        jackedAnim_.reset();
        jacked_ = -1;
    }
    if (jackedAnim_)
        if (const auto p = board_->driver())
            jackedAnim_->update({.act = p->act, .phase = p->phase}, dt);
    if (!board_->done()) return;

    const glm::vec3 at(body * glm::vec4(board_->standing(), 1.0f));
    const glm::vec3 dir = glm::vec3(body[0]);
    const float floor = world_.groundBelow(at.x, at.z, at.y + 0.5f, at.y - 2.0f);
    cars_.leave();
    player_->teleport({at.x, floor + 0.05f, at.z});
    player_->face(std::atan2(dir.x, -dir.z));
    clearBoarding();
}

boarding::Person Play::boardPose(const glm::mat4& body) const {
    boarding::Person p = board_->player();
    if (p.act == anim::Act::Sit || p.act == anim::Act::GetIn) return p;
    const glm::mat3 inverse = glm::transpose(glm::mat3(body));
    const auto centre=cars_.driven()->precisePosition(world_.alpha());
    if (!boardingStarted_) {
        const glm::vec3 forward(std::sin(player_->yaw()), 0.0f, -std::cos(player_->yaw()));
        const glm::vec3 local = inverse * forward;
        return {inverse * glm::vec3(player_->position()-centre), std::atan2(-local.x, -local.z)};
    }
    const auto at=centre+glm::dvec3(glm::mat3(body)*p.at);
    const float ground = world_.groundBelow(at.x, at.z, at.y + 0.6f, at.y - 2.0f);
    if (ground > at.y - 1.99f) p.at += inverse * glm::vec3(0.0f, ground - at.y, 0.0f);
    return p;
}

void Play::boardingSkin(const boarding::Person& person, std::vector<glm::mat4>& skin) const {
    animator_->skin(0.0f, skin);
    if (person.act != anim::Act::GetIn && person.act != anim::Act::Sit) return;
    const auto cabin = gen::carCabin(cars_.drivenModel());
    const float inside = 1.0f - glm::smoothstep(cabin.hinge.x - .06f, cabin.hinge.x + .28f, person.at.x);
    if (inside <= 0.0f) return;
    float crown = 0.0f;
    const float shoulder = people_->look(0).build.height * .8f;
    for (const auto& v : people_->close().front()) {
        if (v.pos.y < shoulder) continue;
        float y = 0.0f;
        for (int i = 0; i < 4; ++i)
            if (v.weights[i] > 0.0f) y += (skin[v.joints[i]] * glm::vec4(v.pos, 1.0f)).y * v.weights[i];
        crown = std::max(crown, y);
    }
    const float clearance = cabin.seat.y + cabin.headroom - person.at.y;
    const auto rest = anim::humanJoints(people_->look(0).build);
    const auto joint = [&](int i) { return glm::vec3(skin[i] * glm::vec4(rest[i], 1.f)); };
    gen::car_detail::fitDriver(skin, joint(anim::bone::Hips), joint(anim::bone::Head), (crown - clearance) * inside);
}

void Play::inCar(const SeatFrame& frame, const boarding::Person& p, const std::vector<glm::mat4>& pose,
                 glm::dvec3& feet, std::vector<glm::mat4>& out) {
    feet = frame.at(p.at);
    const glm::mat4 turn = glm::rotate(glm::mat4(glm::mat3(frame.body)), p.yaw, glm::vec3(0, 1, 0));
    for (const glm::mat4& joint : pose) out.push_back(turn * joint);
}

namespace {
void gripWheel(std::vector<glm::mat4>& nodes, const glm::mat4& wheel, float radius) {
    for (const int arm : {anim::bone::UpperArmL, anim::bone::UpperArmR}) {
        const glm::vec3 shoulder(nodes[arm][3]), elbow(nodes[arm + 1][3]), wrist(nodes[arm + 2][3]);
        const float side = arm == anim::bone::UpperArmL ? 1.0f : -1.0f;
        const glm::vec3 target(wheel * glm::vec4(side * radius, 0.0f, -0.02f, 1.0f));
        const float upper = glm::distance(shoulder, elbow), lower = glm::distance(elbow, wrist);
        const glm::vec3 direction = glm::normalize(target - shoulder);
        const float reach = std::clamp(glm::distance(shoulder, target), std::abs(upper - lower) + 0.001f, upper + lower - 0.001f);
        const glm::vec3 pole(-side * 0.35f, -1.0f, 0.0f);
        const glm::vec3 bend = glm::normalize(pole - direction * glm::dot(pole, direction));
        const float along = (upper * upper - lower * lower + reach * reach) / (2.0f * reach);
        const glm::vec3 newElbow = shoulder + direction * along + bend * std::sqrt(std::max(upper * upper - along * along, 0.0f));
        const glm::vec3 newWrist = shoulder + direction * reach;
        const auto swing = [](glm::mat4& node, glm::vec3 from, glm::vec3 to, glm::vec3 at) {
            node = glm::mat4_cast(glm::quat(glm::normalize(from), glm::normalize(to))) * node;
            node[3] = glm::vec4(at, 1.0f);
        };
        swing(nodes[arm], elbow - shoulder, newElbow - shoulder, shoulder);
        swing(nodes[arm + 1], wrist - elbow, newWrist - newElbow, newElbow);
        swing(nodes[arm + 2], wrist - elbow, newWrist - newElbow, newWrist);
    }
}
}

bool Play::boatHelm(glm::dvec3& feet, std::vector<glm::mat4>& joints, bool external) const {
    if (!external && carCam_.view == CarCamera::View::FirstPerson) return false;
    const auto& boat = *boats_.driven();
    const float alpha = world_.alpha();
    glm::mat4 body = boat.body(alpha);
    body[3] = {0, 0, 0, 1};
    const bool motor = boat.kind() == gen::BoatKind::Motor;
    const glm::vec3 at = gen::helm(boat.kind());
    std::vector<glm::mat4> skin;
    auto nodes = sitting(0).nodes;
    if (motor) {
        const auto seat = glm::rotate(glm::translate(glm::mat4(1.0f), at), 3.14159265f, glm::vec3(0, 1, 0));
        const auto wheel = glm::inverse(seat) * glm::translate(glm::mat4(1.0f), gen::kMotorWheel);
        gripWheel(nodes, wheel, gen::kMotorWheelRadius);
    }
    anim::skinMatrices(people_->rig(0), nodes, glm::mat4(1.0f), skin);
    skin.push_back(glm::mat4(0.0f));
    inCar({boat.precisePosition(alpha),body}, {at, 3.14159265f, anim::Act::Sit}, skin, feet, joints);
    return true;
}

int Play::outfit() const {
    const auto model=cars_.drivenModel();
    return driving() && gen::isFormula(model) ? People::rider(int(model)-int(gen::Model::FormulaRed)) : outfit_;
}

int Play::driverLook(int car) {
    return 1 + car % (People::kVariants - 1);
}

const Play::SittingPose& Play::sitting(int variant) const {
    if (sitting_.empty()) sitting_.resize(people_->rigs().size());
    auto& pose = sitting_[std::size_t(variant)];
    if (pose.nodes.empty()) {
        const auto& rig = people_->rig(variant);
        anim::Animator animator(rig);
        animator.update({.act = anim::Act::Sit}, 0.15f);
        pose.nodes = anim::globals(rig, animator.pose());
        std::vector<glm::mat4> skin;
        anim::skinMatrices(rig, pose.nodes, glm::mat4(1.0f), skin);
        const auto measure = [&](const std::vector<anim::SkinVertex>& mesh) {
            for (const auto& v : mesh) {
                if (v.pos.y < people_->look(variant).build.height * 0.8f) continue;
                float y = 0.0f;
                for (int i = 0; i < 4; ++i)
                    if (v.weights[i] > 0.0f) y += (skin[v.joints[i]] * glm::vec4(v.pos, 1.0f)).y * v.weights[i];
                pose.crown = std::max(pose.crown, y);
            }
        };
        measure(rig.vertices);
        measure(people_->close()[std::size_t(variant)]);
    }
    return pose;
}

void Play::atWheel(gen::Model model, float steer, int variant, const SeatFrame& frame,
                   glm::dvec3& feet, std::vector<glm::mat4>& out) const {
    const auto cabin = gen::carCabin(model);
    const boarding::Person person{cabin.seat, 3.14159265f, anim::Act::Sit};
    const glm::mat4 seat = glm::rotate(glm::translate(glm::mat4(1.0f), person.at), person.yaw, glm::vec3(0, 1, 0));
    const glm::mat4 wheel = glm::inverse(seat) * gen::carSteeringFrame(model, steer);
    const SittingPose& pose = sitting(variant);
    std::vector<glm::mat4> nodes = pose.nodes;
    gen::car_detail::fitDriver(nodes, glm::vec3(nodes[anim::bone::Hips][3]), glm::vec3(nodes[anim::bone::Head][3]),
                               pose.crown - cabin.headroom);
    gen::car_detail::fitLegs(nodes,cabin.floor-cabin.seat.y,gen::isCart(model));
    gripWheel(nodes, wheel, gen::steeringRim(model));
    std::vector<glm::mat4> skin;
    anim::skinMatrices(people_->rig(variant), nodes, glm::mat4(1.0f), skin);
    skin.push_back(glm::mat4(0.0f));                              
    inCar(frame, person, skin, feet, out);
}

bool Play::body(glm::dvec3& feet, std::vector<glm::mat4>& joints, bool external) const {
    if (!player_ || !animator_ || planes_.flying() || riding_ >= 0 || (!external && firstPerson())) return false;
    joints.clear();
    if (driving() && gen::isBike(cars_.drivenModel())) return false;
    if (boating()) return boatHelm(feet, joints, external);
    if (const auto* assault = carAssault(); assault && assault->driver) {
        std::vector<glm::mat4> pose;
        boardingSkin(*assault->driver, pose);
        inCar(SeatFrame(*cars_.driven(),world_.alpha()), *assault->driver, pose, feet, joints);
        return true;
    }
    if (board_) {
        if (!external && driving() && carCam_.view == CarCamera::View::FirstPerson) return false;
        const auto& car = *cars_.driven();
        const SeatFrame frame(car,world_.alpha());
        if (!external && boarding() && gen::isBike(car.spec().model) && follow_.distance<.36f) return false;
        if (driving() || board_->stage() == boarding::Stage::OpenOut) {
            atWheel(cars_.drivenModel(), car.steering(), outfit(), frame, feet, joints);
        } else {
            std::vector<glm::mat4> pose;
            const auto person = boardPose(frame.body);
            if (gen::isBike(car.spec().model) && person.act==anim::Act::GetIn) {
                feet=frame.at();
                anim::mount::draw(people_->rig(0),people_->look(0).build,car.spec().model,
                                  frame.body,person.phase,0.f,car.steering(),joints);
                return true;
            }
            boardingSkin(person, pose);
            inCar(frame, person, pose, feet, joints);
        }
        return true;
    }
    if (doll_) {                                         
        std::vector<glm::mat4> nodes;
        feet = doll_->preciseHips();
        doll_->nodes(nodes,feet);
        for (const anim::Joint& j : people_->rig(0).joints) joints.push_back(nodes[std::size_t(j.node)] * j.inverseBind);
        joints.push_back(glm::mat4(0.0f));
        return true;
    }
    feet = player_->drawnPosition(world_.alpha());
    const auto offset = followOrigin_ + glm::dvec3(follow_.eye()) - feet;
    if (!external && follow_.placed && offset.y < 2. && glm::length(glm::dvec2(offset.x, offset.z)) < .36) return false;
    if (swimming()) {
        const auto v=player_->velocity();
        const float stroke=glm::smoothstep(.1f,2.4f,glm::length(glm::vec2(v.x,v.z)));
        const float seconds=float(time_)*.42f+.32f*player_->swimDistance();
        feet.y+=phys::Player::kSwimDepth;
        anim::airWaterSkin(people_->rig(0),{true,seconds,stroke},player_->yaw(),joints);
    } else if (descent_.active()) {
        anim::airWaterSkin(people_->rig(0),descentPose(descent_,player_->velocity()),player_->yaw(),joints);
    } else animator_->skin(player_->yaw(), joints);
    return true;
}

glm::vec3 Play::drawnFeet() const {
    if (board_) {
        const glm::mat4 body = cars_.driven()->body(world_.alpha());
        return glm::vec3(body * glm::vec4(boardPose(body).at, 1.0f));
    }
    return player_ ? player_->drawnFeet(world_.alpha()) : glm::vec3(0.0f);
}
