// Skeletal animation data and maths (pure, no GL, unit-tested). A Rig is a node tree (glTF
// style) with its clips and one triangle list whose vertices are bound to up to 4 joints, in
// character space: feet on y = 0, facing -z. A Pose holds a local transform per node. People
// are built in anim/human.hpp; cars reuse SkinVertex for their body and wheels.
#pragma once

#include "material_id.hpp"

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <string>
#include <string_view>
#include <vector>

namespace anim {

struct Trs {
    glm::vec3 t{0.0f};
    glm::quat r{1.0f, 0.0f, 0.0f, 0.0f};
    glm::vec3 s{1.0f};
};
using Pose = std::vector<Trs>;  // one per node

struct Node {
    std::string name;
    int parent = -1;
    Trs rest;
};

struct Joint {
    int node = 0;
    glm::mat4 inverseBind{1.0f};
};

struct Channel {
    enum Path { Translation, Rotation, Scale };
    int node = 0;
    Path path = Rotation;
    bool step = false;
    std::vector<float> times;
    std::vector<glm::vec4> values;  // xyz, or quaternion xyzw
};

struct Clip {
    std::string name;
    float duration = 0.0f;
    std::vector<Channel> channels;
};

struct SkinVertex {
    glm::vec3 pos{0.0f}, normal{0.0f, 1.0f, 0.0f};
    glm::vec2 uv{0.0f};  // metres, for the material textures
    glm::vec3 color{1.0f};  // the material's base colour (linear)
    glm::u8vec4 joints{0};  // indices into Rig::joints
    glm::vec4 weights{1.0f, 0.0f, 0.0f, 0.0f};
    Material material = Material::TrimPaint;
    std::uint32_t windowId = 0;  // a fence panel's pattern (fenceId)
};

struct Rig {
    std::vector<Node> nodes;
    std::vector<Joint> joints;
    std::vector<Clip> clips;
    std::vector<SkinVertex> vertices;  // triangles
    int clip(std::string_view name) const;  // -1 if missing
    int node(std::string_view name) const;
};

Pose restPose(const Rig& rig);
// Sets the nodes `clip` animates to their value at `t` seconds (wrapped if loop, else clamped).
void sample(const Clip& clip, float t, bool loop, Pose& pose);
// a = mix(a, b, w) per node (rotations by shortest slerp); masked: weight w * mask[node].
void blend(Pose& a, const Pose& b, float w);
void blend(Pose& a, const Pose& b, float w, const std::vector<float>& mask);
// 1 for `root` and every node under it, 0 elsewhere.
std::vector<float> subtreeMask(const Rig& rig, int root);
// Node transforms in model space.
std::vector<glm::mat4> globals(const Rig& rig, const Pose& pose);
// Per joint: model * global * inverseBind (what the vertex shader multiplies by).
void skinMatrices(const Rig& rig, const std::vector<glm::mat4>& global, const glm::mat4& model,
                  std::vector<glm::mat4>& out);

}  // namespace anim
