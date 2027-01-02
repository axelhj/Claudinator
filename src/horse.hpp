#pragma once
#include "anim/rig.hpp"
#include <array>
#include <vector>

namespace town { class Plan; }

namespace horse {
enum Bone { Barrel, Neck, Head, Tail, Switch, Leg, Count=Leg+4*3 };
constexpr float height=2.36f;
constexpr glm::vec3 hip(int i) {
    return {i%2 ? .166f : -.166f,1.30f,i<2 ? .61f : -.66f};
}
constexpr glm::vec3 knee(int i) {
    return {hip(i).x,.56f,i<2 ? .62f : -.88f};
}
constexpr glm::vec3 fetlock(int i) {
    return {hip(i).x,.174f,i<2 ? .59f : -.835f};
}

std::vector<anim::SkinVertex> model(bool giant);

struct Pose {
    glm::dvec3 origin;
    glm::dvec2 direction;
    std::array<glm::mat4,Count> joints;
};
struct Trail {
    glm::dvec2 centre{},right{1,0},front{0,1},radii{};
    bool giant=false;
    double size() const { return giant ? 1000. : 7.; }
    double period() const { return giant ? 178. : 53.; }
    bool visible(glm::dvec3 eye) const;
    Pose pose(const town::Plan& plan,double seconds) const;
    glm::dvec2 point(double phase) const;
};
struct Pair {
    explicit Pair(const town::Plan& world);
    const town::Plan& plan;
    std::array<Trail,2> trails{};
};
}
