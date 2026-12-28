#include "military_people.hpp"

#include "anim/field_kit.hpp"
#include "anim/poser.hpp"
#include "rng.hpp"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace military {

namespace {

constexpr int first = People::kVariants + People::kGivers;
constexpr float pi = std::numbers::pi_v<float>;

glm::quat align(glm::vec3 from, glm::vec3 to) {
    // All limb bends in these poses are well short of a half turn.
    from = glm::normalize(from);
    to = glm::normalize(to);
    return glm::normalize(glm::quat(1.f + glm::dot(from, to), glm::cross(from, to)));
}

struct Arm {
    glm::quat upper, lower, hand;
};

// Solve once in the bind pose. Walking twists the whole chest, so the support
// hand follows the fore-end and cannot swing away with the walking clip.
Arm reach(kit::Type type, bool right) {
    const auto j = anim::humanJoints({});
    const int arm = right ? anim::bone::UpperArmR : anim::bone::UpperArmL;
    const auto shoulder = j[arm], a = j[arm + 1] - shoulder, b = j[arm + 2] - j[arm + 1];
    const float sign = right ? 1.f : -1.f;
    const auto grip = kit::grip(type, sign);
    const auto palm = glm::normalize(glm::vec3(-.57f * sign, right ? -.08f : .19f, -.82f));
    const auto wrist = grip - palm * .078f;
    const auto direction = glm::normalize(wrist - shoulder);
    const float distance = glm::length(wrist - shoulder);
    const float along = .5f * (distance + (glm::dot(a, a) - glm::dot(b, b)) / distance);
    const auto pole = glm::vec3(sign * .60f, -1.f, .12f);
    const auto out = glm::normalize(pole - direction * glm::dot(direction, pole));
    const auto elbow = shoulder + direction * along + out * std::sqrt(std::max(0.f, glm::dot(a, a) - along * along));
    const auto upper = align(a, elbow - shoulder);
    const auto lower = align(b, wrist - elbow);
    return {upper, glm::inverse(upper) * lower, glm::inverse(lower) * align({0,-1,0}, palm)};
}

void hold(anim::Pose& pose, kit::Type type) {
    if (type == kit::Type::Flight) return;
    if (type == kit::Type::Radio) {
        const auto nod = glm::angleAxis(-.23f, glm::vec3(1,0,0));
        pose[anim::bone::Head].r *= nod;
        pose[anim::bone::Neck].r *= nod;
    }
    static const Arm rifle[]{reach(kit::Type::Line, false), reach(kit::Type::Line, true)};
    static const Arm radio[]{reach(kit::Type::Radio, false), reach(kit::Type::Radio, true)};
    for (int i = 0; i < 2; ++i) {
        const Arm& arm = type == kit::Type::Radio ? radio[i] : rifle[i];
        const int base = i ? anim::bone::ShoulderR : anim::bone::ShoulderL;
        pose[base].r = {1,0,0,0};
        pose[base+1].r = arm.upper;
        pose[base+2].r = arm.lower;
        pose[base+3].r = arm.hand;
    }
}

}

anim::Look kit::uniform(std::uint64_t seed, int index) {
    auto look = anim::randomLook(rng::hash(seed, 0xC4A0, index), anim::Sex::Male);
    look.build = {}; // Equipment dimensions and the two-hand grips use this skeleton.
    look.hat = anim::Hat::None;
    look.hair = anim::Hair::Bald;
    look.beard = false;
    look.top = anim::Top::TrackJacket;
    look.bottom = anim::Bottom::Chinos;
    look.shoes = anim::Shoes::Boots;
    look.topColor = camo(index) ? glm::vec3(.105f,.134f,.051f) : glm::vec3(.024f,.029f,.037f);
    look.accent = look.topColor;
    look.bottomColor = look.topColor * .87f;
    look.shoeColor = {.016f,.016f,.014f};
    return look;
}

int variant(int side, Role role) {
    auto type = kit::Type::Line;
    if (role == Role::Ops) type = kit::Type::Assault;
    if (role == Role::Drone) type = kit::Type::Radio;
    if (role == Role::Pilot) type = kit::Type::Flight;
    return first + (side == 2 ? 4 : 0) + int(type);
}

void append(const People& people, glm::dvec3 feet, float yaw, int side, Role role, float phase, bool walking,
            std::vector<int>& variants, std::vector<glm::dvec3>& positions, std::vector<glm::mat4>& joints,
            battle::Posture posture,glm::vec3 up,std::optional<float> aim) {
    const int id = variant(side, role);
    const auto& rig = people.rig(id);
    using P=battle::Posture;
    const bool fallen=posture==P::Fallen;
    const bool prone=fallen && std::cos(yaw*17.f)<-.25f;
    const char* action=fallen ? (prone ? "GetUpFront" : "Death") : posture==P::Seated ? "Sit" : walking ? "Walking" : "Idle";
    const auto& clip=rig.clips[std::size_t(rig.clip(action))];
    auto pose=anim::restPose(rig);
    if (posture==P::Climbing) {
        anim::posing::Poser p(rig,{});
        p.hips({0,-.08f,0},anim::posing::euler(0));
        p.torso(.14f,.07f*std::cos(phase),.24f);
        for (int side=0;side<2;++side) {
            const float stride=(side ? 1.f : -1.f)*std::sin(phase);
            auto foot=p.joint(side ? anim::bone::FootR : anim::bone::FootL);
            foot.y+=.21f+.16f*stride;
            foot.z-=.33f;
            p.leg(side,foot,.06f);
            p.arm(side,1.76f-.48f*stride,.13f,.64f);
        }
        pose=std::move(p.pose);
    } else if (posture==P::Seated && role==Role::Infantry) {
        // The seated clip is a vehicle pose with feet on the pedals.
        // Dugout chairs stand 46 cm over the floor, with room for boots.
        anim::posing::Poser p(rig,{});
        p.hips({0,.10f-p.joint(anim::bone::Hips).y,0},anim::posing::euler(.08f));
        p.torso(.12f,0,-.05f);
        for (int side=0;side<2;++side) {
            const auto foot=p.joint(side ? anim::bone::FootR : anim::bone::FootL);
            p.leg(side,{foot.x*1.7f,foot.y-.46f,side ? -.53f : -.44f},0);
        }
        pose=std::move(p.pose);
    } else if (posture==P::Crouching) {
        anim::posing::Poser p(rig,{});
        p.hips({0,-.46f,.09f},anim::posing::euler(0));
        p.torso(.24f,.08f*std::sin(phase),-.08f);
        p.feet(.04f);
        pose=std::move(p.pose);
    } else if (prone) anim::sample(clip,std::max(0.f,clip.duration-phase*1.8f),false,pose);
    else if (fallen) anim::sample(clip,std::min(phase,clip.duration),false,pose);
    else anim::sample(clip,phase*clip.duration/(2.f*pi),true,pose);
    if (posture==P::Seated || posture==P::Crouching) {
        const float turn=.24f*std::sin(phase*1.71f)+.19f*std::sin(phase*.61f);
        pose[anim::bone::Chest].r*=anim::posing::euler(-.12f+.09f*std::cos(phase),turn*.44f);
        pose[anim::bone::Head].r*=anim::posing::euler(.17f*std::sin(phase*1.26f),turn);
    }
    if (!fallen && posture!=P::Climbing) hold(pose,kit::type(id-first));
    if (aim && !fallen && posture!=P::Climbing) {
        // The carried rifle is bound to the chest. Rotate the torso from
        // low ready onto the actual firing line, keeping both hand grips.
        const auto raised=align(kit::rifleAxis(),{0,std::sin(*aim),-std::cos(*aim)});
        const auto hips=pose[anim::bone::Hips].r;
        const auto torso=glm::slerp(glm::quat(1,0,0,0),raised,.5f);
        pose[anim::bone::Spine].r=glm::inverse(hips)*torso;
        pose[anim::bone::Chest].r=torso;
        pose[anim::bone::Neck].r=glm::inverse(torso);
        pose[anim::bone::Head].r=glm::inverse(torso)*anim::posing::euler(*aim);
    }
    const auto turn=glm::rotate(glm::mat4_cast(align({0,1,0},up)),yaw+pi,glm::vec3(0,1,0));
    const auto global = anim::globals(rig, pose);
    for (const auto& joint : rig.joints)
        joints.push_back(turn * global[std::size_t(joint.node)] * joint.inverseBind);
    joints.emplace_back(0.f); // The shared player accessory slot stays hidden.
    variants.push_back(id);
    positions.push_back(feet);
}

}
