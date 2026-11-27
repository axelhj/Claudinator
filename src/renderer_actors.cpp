// Renderer: the people and the moving cars (skinned draws), set once per frame.
#include "renderer.hpp"

#include "gen/car.hpp"

#include <glm/gtc/matrix_transform.hpp>

#include <cstddef>
#include <vector>

void Renderer::initCharacters(const std::vector<anim::Rig>& variants, const std::vector<anim::SkinVertex>& extra,
                              int joints) {
    characters_ = std::vector<Skinned>(variants.size());
    characterJoints_ = joints;
    for (std::size_t i = 0; i < variants.size(); ++i) {
        std::vector<anim::SkinVertex> v = variants[i].vertices;
        v.insert(v.end(), extra.begin(), extra.end());
        characters_[i].init(v, joints);
    }
}

void Renderer::setCharacters(const std::vector<int>& variants, const std::vector<glm::dvec3>& origins,
                             const std::vector<glm::mat4>& joints) {
    std::vector<std::vector<glm::dvec3>> feet(characters_.size());
    std::vector<std::vector<glm::mat4>> mats(characters_.size());
    const std::size_t n = std::size_t(characterJoints_);
    for (std::size_t i = 0; i < variants.size(); ++i) {
        const std::size_t v = std::size_t(variants[i]);
        if (v >= characters_.size() || (i + 1) * n > joints.size()) continue;
        feet[v].push_back(origins[i]);
        mats[v].insert(mats[v].end(), joints.begin() + std::ptrdiff_t(i * n), joints.begin() + std::ptrdiff_t((i + 1) * n));
    }
    for (std::size_t v = 0; v < characters_.size(); ++v) characters_[v].set(std::move(feet[v]), std::move(mats[v]));
}

void Renderer::setVehicles(const std::vector<VehicleDraw>& vehicles) {
    struct Batch {
        std::vector<glm::dvec3> origins;
        std::vector<glm::mat4> joints;
    };
    std::map<std::uint64_t, Batch> batches;
    for (const VehicleDraw& d : vehicles) {
        const glm::uvec3 c(glm::clamp(d.paint, 0.0f, 1.0f) * 255.0f + 0.5f);
        const std::uint64_t key = std::uint64_t(d.model) << 24 | c.r << 16 | c.g << 8 | c.b;
        Skinned& s = vehicles_[key];
        if (!s.ready()) {  // body on joint 0, the wheels on 1..4
            std::vector<anim::SkinVertex> v;
            const auto add = [&](const std::vector<Vertex>& mesh, int joint) {
                for (const Vertex& x : mesh) {
                    anim::SkinVertex sv;
                    sv.pos = x.pos;
                    sv.normal = x.normal;
                    sv.material = Material(x.material);
                    sv.color = sv.material == Material::CarPaint ? x.color * glm::vec3(c) / 255.0f : x.color;
                    sv.joints = glm::u8vec4(std::uint8_t(joint), 0, 0, 0);
                    v.push_back(sv);
                }
            };
            add(gen::carBody(d.model), 0);
            const std::vector<Vertex> wheel = gen::carWheel(d.model);
            for (int w = 1; w <= 4; ++w) add(wheel, w);
            s.init(v, 5);
        }
        Batch& b = batches[key];
        b.origins.push_back(d.origin);
        b.joints.insert(b.joints.end(), d.joints.begin(), d.joints.end());
    }
    for (auto& [key, s] : vehicles_) {
        const auto it = batches.find(key);
        if (it == batches.end()) s.set({}, {});
        else s.set(std::move(it->second.origins), std::move(it->second.joints));
    }
}
