#pragma once

#include "anim/human_mesh.hpp"

namespace military::kit {

enum class Type { Line, Assault, Radio, Flight };
inline constexpr int kLooks = 8;

constexpr Type type(int index) { return Type(index % 4); }
constexpr bool camo(int index) { return index >= 4; }
anim::Look uniform(std::uint64_t seed, int index);
std::vector<anim::SkinVertex> dressed(const anim::Look& look, int index, bool close);

// Equipment is rigid in chest space. The left and right grips drive the arms.
glm::vec3 rifleAxis();
glm::vec3 grip(Type t, float side);

}
