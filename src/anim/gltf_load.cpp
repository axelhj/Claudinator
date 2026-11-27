// glTF loading for anim::Rig (cgltf): nodes, the skins' joints, every mesh primitive (skinned
// or rigidly parented to its node) as one triangle list, and the T/R/S animation channels
// (morph-target weights are ignored; cubic splines are read at their keys).
#define CGLTF_IMPLEMENTATION
#define GLM_ENABLE_EXPERIMENTAL  // gtx/matrix_decompose
#include <cgltf.h>

#include "anim/rig.hpp"

#include <glm/gtc/type_ptr.hpp>
#include <glm/gtx/matrix_decompose.hpp>

#include <map>
#include <memory>

namespace anim {

namespace {

constexpr const char* kPaintMaterial = "Main";  // RobotExpressive's body colour

Trs restOf(const cgltf_node& n) {
    Trs x;
    if (n.has_matrix) {
        glm::vec3 skew;
        glm::vec4 persp;
        glm::decompose(glm::make_mat4(n.matrix), x.s, x.r, x.t, skew, persp);
        return x;
    }
    if (n.has_translation) x.t = glm::make_vec3(n.translation);
    if (n.has_rotation) x.r = glm::quat(n.rotation[3], n.rotation[0], n.rotation[1], n.rotation[2]);
    if (n.has_scale) x.s = glm::make_vec3(n.scale);
    return x;
}

glm::vec4 readVec(const cgltf_accessor* a, std::size_t i) {
    glm::vec4 v(0.0f, 0.0f, 0.0f, 1.0f);
    cgltf_accessor_read_float(a, i, &v.x, cgltf_num_components(a->type));
    return v;
}

}  // namespace

std::optional<Rig> loadGltf(const std::string& path, std::string& error) {
    cgltf_options options{};
    cgltf_data* raw = nullptr;
    if (cgltf_parse_file(&options, path.c_str(), &raw) != cgltf_result_success) {
        error = "cannot parse " + path;
        return std::nullopt;
    }
    const std::unique_ptr<cgltf_data, decltype(&cgltf_free)> data(raw, cgltf_free);
    if (cgltf_load_buffers(&options, raw, path.c_str()) != cgltf_result_success) {
        error = "cannot load the buffers of " + path;
        return std::nullopt;
    }
    Rig rig;
    for (std::size_t i = 0; i < raw->nodes_count; ++i) {
        const cgltf_node& n = raw->nodes[i];
        rig.nodes.push_back({n.name ? n.name : "", n.parent ? int(cgltf_node_index(raw, n.parent)) : -1, restOf(n)});
    }

    // Joints: each skin's joints with their inverse bind matrices, then one per rigid part.
    std::vector<std::vector<int>> skinJoints(raw->skins_count);
    for (std::size_t s = 0; s < raw->skins_count; ++s) {
        const cgltf_skin& skin = raw->skins[s];
        for (std::size_t j = 0; j < skin.joints_count; ++j) {
            Joint joint{int(cgltf_node_index(raw, skin.joints[j])), glm::mat4(1.0f)};
            if (skin.inverse_bind_matrices)
                cgltf_accessor_read_float(skin.inverse_bind_matrices, j, glm::value_ptr(joint.inverseBind), 16);
            skinJoints[s].push_back(int(rig.joints.size()));
            rig.joints.push_back(joint);
        }
    }
    std::map<int, int> rigidJoint;  // node -> joint

    for (std::size_t ni = 0; ni < raw->nodes_count; ++ni) {
        const cgltf_node& node = raw->nodes[ni];
        if (!node.mesh) continue;
        const int skin = node.skin ? int(node.skin - raw->skins) : -1;
        int rigid = -1;
        if (skin < 0) {
            if (!rigidJoint.contains(int(ni))) {
                rigidJoint[int(ni)] = int(rig.joints.size());
                rig.joints.push_back({int(ni), glm::mat4(1.0f)});
            }
            rigid = rigidJoint[int(ni)];
        }
        for (std::size_t pi = 0; pi < node.mesh->primitives_count; ++pi) {
            const cgltf_primitive& prim = node.mesh->primitives[pi];
            if (prim.type != cgltf_primitive_type_triangles) continue;
            const cgltf_accessor *pos = nullptr, *nrm = nullptr, *jnt = nullptr, *wgt = nullptr;
            for (std::size_t a = 0; a < prim.attributes_count; ++a) {
                const cgltf_attribute& at = prim.attributes[a];
                if (at.type == cgltf_attribute_type_position) pos = at.data;
                if (at.type == cgltf_attribute_type_normal) nrm = at.data;
                if (at.type == cgltf_attribute_type_joints && at.index == 0) jnt = at.data;
                if (at.type == cgltf_attribute_type_weights && at.index == 0) wgt = at.data;
            }
            if (!pos) continue;
            glm::vec3 color(0.8f);
            if (prim.material && prim.material->has_pbr_metallic_roughness)
                color = glm::make_vec3(prim.material->pbr_metallic_roughness.base_color_factor);
            // The body colour is a paint: white here, the tint (Rig::paint) chooses it.
            const bool paint = prim.material && prim.material->name && std::string(prim.material->name) == kPaintMaterial;
            if (paint) rig.paint = color, color = glm::vec3(1.0f);
            const std::size_t count = prim.indices ? prim.indices->count : pos->count;
            for (std::size_t k = 0; k < count; ++k) {
                const std::size_t i = prim.indices ? cgltf_accessor_read_index(prim.indices, k) : k;
                SkinVertex v;
                v.pos = glm::vec3(readVec(pos, i));
                if (nrm) v.normal = glm::normalize(glm::vec3(readVec(nrm, i)));
                v.color = color;
                if (paint) v.material = Material::CarPaint;
                if (skin >= 0 && jnt && wgt) {
                    cgltf_uint j[4] = {0, 0, 0, 0};
                    cgltf_accessor_read_uint(jnt, i, j, 4);
                    for (int c = 0; c < 4; ++c)
                        v.joints[c] = std::uint8_t(skinJoints[std::size_t(skin)][std::min<std::size_t>(j[c], skinJoints[std::size_t(skin)].size() - 1)]);
                    v.weights = readVec(wgt, i);
                    const float sum = v.weights.x + v.weights.y + v.weights.z + v.weights.w;
                    v.weights = sum > 0.0f ? v.weights / sum : glm::vec4(1, 0, 0, 0);
                } else {
                    v.joints = glm::u8vec4(std::uint8_t(rigid >= 0 ? rigid : 0), 0, 0, 0);
                }
                rig.vertices.push_back(v);
            }
        }
    }
    if (rig.joints.size() > 255) {
        error = "more than 255 joints in " + path;
        return std::nullopt;
    }

    for (std::size_t ai = 0; ai < raw->animations_count; ++ai) {
        const cgltf_animation& a = raw->animations[ai];
        Clip clip;
        clip.name = a.name ? a.name : "";
        for (std::size_t ci = 0; ci < a.channels_count; ++ci) {
            const cgltf_animation_channel& ch = a.channels[ci];
            if (!ch.target_node || !ch.sampler) continue;
            Channel c;
            c.node = int(cgltf_node_index(raw, ch.target_node));
            if (ch.target_path == cgltf_animation_path_type_translation) c.path = Channel::Translation;
            else if (ch.target_path == cgltf_animation_path_type_rotation) c.path = Channel::Rotation;
            else if (ch.target_path == cgltf_animation_path_type_scale) c.path = Channel::Scale;
            else continue;
            const cgltf_animation_sampler& s = *ch.sampler;
            c.step = s.interpolation == cgltf_interpolation_type_step;
            const bool cubic = s.interpolation == cgltf_interpolation_type_cubic_spline;
            for (std::size_t k = 0; k < s.input->count; ++k) {
                float t = 0.0f;
                cgltf_accessor_read_float(s.input, k, &t, 1);
                c.times.push_back(t);
                c.values.push_back(readVec(s.output, cubic ? 3 * k + 1 : k));
                clip.duration = std::max(clip.duration, t);
            }
            clip.channels.push_back(std::move(c));
        }
        rig.clips.push_back(std::move(clip));
    }
    fitRig(rig);
    return rig;
}

}  // namespace anim
