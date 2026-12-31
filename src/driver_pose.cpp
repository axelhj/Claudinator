#include "driver_pose.hpp"
#include "boarding.hpp"
#include "gen/car_driver.hpp"
#include <glm/gtc/quaternion.hpp>

namespace driver {
void place(const SeatFrame& frame, const boarding::Person& p, const std::vector<glm::mat4>& pose,
           glm::dvec3& feet, std::vector<glm::mat4>& out) {
    feet = frame.at(p.at);
    const glm::mat4 turn = glm::rotate(glm::mat4(glm::mat3(frame.body)), p.yaw, glm::vec3(0, 1, 0));
    for (const glm::mat4& joint : pose) out.push_back(turn * joint);
}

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

const play_state::SittingPose& sitting(const People& people,int variant,
                                     std::vector<play_state::SittingPose>& cache) {
    if (cache.empty()) cache.resize(people.rigs().size());
    auto& pose = cache[std::size_t(variant)];
    if (pose.nodes.empty()) {
        const auto& rig = people.rig(variant);
        anim::Animator animator(rig);
        animator.update({.act = anim::Act::Sit}, 0.15f);
        pose.nodes = anim::globals(rig, animator.pose());
        std::vector<glm::mat4> skin;
        anim::skinMatrices(rig, pose.nodes, glm::mat4(1.0f), skin);
        const auto measure = [&](const std::vector<anim::SkinVertex>& mesh) {
            for (const auto& v : mesh) {
                if (v.pos.y < people.look(variant).build.height * 0.8f) continue;
                float y = 0.0f;
                for (int i = 0; i < 4; ++i)
                    if (v.weights[i] > 0.0f) y += (skin[v.joints[i]] * glm::vec4(v.pos, 1.0f)).y * v.weights[i];
                pose.crown = std::max(pose.crown, y);
            }
        };
        measure(rig.vertices);
        measure(people.close()[std::size_t(variant)]);
    }
    return pose;
}

void draw(const People& people,int variant,const play_state::SittingPose& pose,
          gen::Model model,float steer,const SeatFrame& frame,glm::dvec3& feet,std::vector<glm::mat4>& out) {
    const auto cabin = gen::carCabin(model);
    const boarding::Person person{cabin.seat, 3.14159265f, anim::Act::Sit};
    const glm::mat4 seat = glm::rotate(glm::translate(glm::mat4(1.0f), person.at), person.yaw, glm::vec3(0, 1, 0));
    const glm::mat4 wheel = glm::inverse(seat) * gen::carSteeringFrame(model, steer);
    std::vector<glm::mat4> nodes = pose.nodes;
    gen::car_detail::fitDriver(nodes, glm::vec3(nodes[anim::bone::Hips][3]), glm::vec3(nodes[anim::bone::Head][3]),
                               pose.crown - cabin.headroom);
    gen::car_detail::fitLegs(nodes,cabin.floor-cabin.seat.y,gen::isCart(model));
    gripWheel(nodes, wheel, gen::steeringRim(model));
    std::vector<glm::mat4> skin;
    anim::skinMatrices(people.rig(variant), nodes, glm::mat4(1.0f), skin);
    skin.push_back(glm::mat4(0.0f));
    place(frame, person, skin, feet, out);
}

}
