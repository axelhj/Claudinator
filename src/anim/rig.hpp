// Skeletal animation data and maths (pure, no GL, unit-tested). A Rig is a glTF node tree with
// its clips and one triangle list whose vertices are bound to up to 4 joints; parts that are
// rigidly parented to a node (not skinned) become one-joint vertices of that node, so
// everything draws through the same skinning path. A Pose holds a local transform per node.
// Loading is in gltf_load.cpp (cgltf).
#pragma once

#include "material_id.hpp"

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <optional>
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
    glm::vec3 color{1.0f};  // the material's base colour (linear)
    glm::u8vec4 joints{0};  // indices into Rig::joints
    glm::vec4 weights{1.0f, 0.0f, 0.0f, 0.0f};
    Material material = Material::TrimPaint;
};

struct Rig {
    std::vector<Node> nodes;
    std::vector<Joint> joints;
    glm::vec3 paint{1.0f};  // the paintable material's own colour (its vertices are white)
    std::vector<Clip> clips;
    std::vector<SkinVertex> vertices;  // triangles
    // Model space -> character space: feet on y = 0, facing -z, kHeight metres tall.
    glm::mat4 fit{1.0f};
    int clip(std::string_view name) const;  // -1 if missing
    int node(std::string_view name) const;
};

inline constexpr float kHeight = 1.8f;

// Loads a .glb / .gltf and fits it (Rig::fit). Empty with `error` set on failure.
// Loads a glTF character; the material named "Main" becomes Material::CarPaint (tintable).
std::optional<Rig> loadGltf(const std::string& path, std::string& error);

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
// Per joint: model * fit * global * inverseBind (what the vertex shader multiplies by).
void skinMatrices(const Rig& rig, const std::vector<glm::mat4>& global, const glm::mat4& model,
                  std::vector<glm::mat4>& out);
// Fits `rig`: computes Rig::fit from the rest pose's bounds.
void fitRig(Rig& rig);

}  // namespace anim
