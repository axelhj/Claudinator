#pragma once

#include "vertex_pack.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <optional>
#include <memory>

namespace terrain {

class GroundSurface {
public:
    explicit GroundSurface(const pack::Mesh& mesh, bool encoded = false) {
        for (std::size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
            const auto& a = mesh.vertices[mesh.indices[i]];
            const auto& b = mesh.vertices[mesh.indices[i + 1]];
            const auto& c = mesh.vertices[mesh.indices[i + 2]];
            if ((a.normalMaterial >> 24) != std::uint32_t(Material::Ground)) continue;
            const glm::vec2 ab(b.pos.x - a.pos.x, b.pos.z - a.pos.z);
            const glm::vec2 ac(c.pos.x - a.pos.x, c.pos.z - a.pos.z);
            const float determinant = ab.x * ac.y - ab.y * ac.x;
            if (std::abs(determinant) < 1e-5f) continue;
            const glm::vec3 from = encoded
                ? glm::vec3(std::bit_cast<float>(a.windowId), std::bit_cast<float>(b.windowId), std::bit_cast<float>(c.windowId))
                : glm::vec3(a.pos.y, b.pos.y, c.pos.y);
            triangles_.push_back({a.pos, b.pos, c.pos, from, determinant});
        }
        if (triangles_.empty()) return;
        lo_ = hi_ = glm::vec2(triangles_.front().a.x, triangles_.front().a.z);
        for (const auto& t : triangles_)
            for (const auto p : {t.a, t.b, t.c}) {
                lo_ = glm::min(lo_, glm::vec2(p.x, p.z));
                hi_ = glm::max(hi_, glm::vec2(p.x, p.z));
            }
        for (std::uint32_t i = 0; i < triangles_.size(); ++i) {
            const auto& t = triangles_[i];
            const auto a = bin(glm::min(glm::min(glm::vec2(t.a.x, t.a.z), glm::vec2(t.b.x, t.b.z)), glm::vec2(t.c.x, t.c.z)));
            const auto b = bin(glm::max(glm::max(glm::vec2(t.a.x, t.a.z), glm::vec2(t.b.x, t.b.z)), glm::vec2(t.c.x, t.c.z)));
            for (int z = a.y; z <= b.y; ++z)
                for (int x = a.x; x <= b.x; ++x) bins_[std::size_t(z * kSide + x)].push_back(i);
        }
    }

    std::optional<float> height(glm::vec2 at, float weight = 1.0f) const {
        if (triangles_.empty() || glm::any(glm::lessThan(at, lo_ - 0.01f)) ||
            glm::any(glm::greaterThan(at, hi_ + 0.01f))) return {};
        const auto xy = bin(at);
        std::optional<float> out;
        for (const auto i : bins_[std::size_t(xy.y * kSide + xy.x)]) {
            const auto& t = triangles_[i];
            const glm::vec2 d = at - glm::vec2(t.a.x, t.a.z);
            const glm::vec2 ab(t.b.x - t.a.x, t.b.z - t.a.z), ac(t.c.x - t.a.x, t.c.z - t.a.z);
            const float b = (d.x * ac.y - d.y * ac.x) / t.determinant;
            const float c = (ab.x * d.y - ab.y * d.x) / t.determinant;
            if (b < -1e-5f || c < -1e-5f || b + c > 1.00001f) continue;
            const glm::vec3 heights = glm::mix(t.from, glm::vec3(t.a.y, t.b.y, t.c.y), weight);
            const float h = glm::dot(glm::vec3(1.0f - b - c, b, c), heights);
            if (!out || h > *out) out = h;
        }
        return out;
    }

private:
    static constexpr int kSide = 32;
    struct Triangle { glm::vec3 a, b, c, from; float determinant; };
    glm::ivec2 bin(glm::vec2 p) const {
        const auto scaled = (p - lo_) / glm::max(hi_ - lo_, glm::vec2(0.001f)) * float(kSide);
        return glm::clamp(glm::ivec2(glm::floor(scaled)), glm::ivec2(0), glm::ivec2(kSide - 1));
    }
    glm::vec2 lo_{0.0f}, hi_{0.0f};
    std::vector<Triangle> triangles_;
    std::array<std::vector<std::uint32_t>, kSide * kSide> bins_;
};

struct GroundSource {
    std::shared_ptr<const GroundSurface> surface;
    glm::dvec3 origin{0.0};
    float weight = 1.0f;
};

struct GroundPatch {
    explicit GroundPatch(const pack::Mesh& source) {
        std::vector<bool> used(source.vertices.size());
        for (std::size_t i = 0; i + 2 < source.indices.size(); i += 3)
            if ((source.vertices[source.indices[i]].normalMaterial >> 24) == std::uint32_t(Material::Ground))
                for (int k = 0; k < 3; ++k) used[source.indices[i + std::size_t(k)]] = true;
        std::vector<std::uint32_t> mapping(source.vertices.size());
        for (std::uint32_t i = 0; i < used.size(); ++i)
            if (used[i]) {
                mapping[i] = std::uint32_t(mesh.vertices.size());
                mesh.vertices.push_back(source.vertices[i]);
                gpuIndices.push_back(i);
            }
        for (std::size_t i = 0; i + 2 < source.indices.size(); i += 3)
            if (used[source.indices[i]])
                for (int k = 0; k < 3; ++k) mesh.indices.push_back(mapping[source.indices[i + std::size_t(k)]]);
    }
    pack::Mesh mesh;
    std::vector<std::uint32_t> gpuIndices;
};

inline void morphGround(pack::Mesh& mesh, glm::dvec3 origin, const GroundSurface* previous,
                        glm::dvec3 previousOrigin = glm::dvec3(0.0), float previousWeight = 1.0f) {
    const GroundSurface target(mesh);
    for (auto& vertex : mesh.vertices) {
        if ((vertex.normalMaterial >> 24) != std::uint32_t(Material::Ground)) continue;
        float height = vertex.pos.y;
        if (previous) {
            const auto relative = origin - previousOrigin;
            if (const auto old = previous->height(glm::vec2(glm::dvec2(vertex.pos.x, vertex.pos.z) + glm::dvec2(relative.x, relative.z)), previousWeight))
                height = *old - float(relative.y) + vertex.pos.y - target.height({vertex.pos.x, vertex.pos.z}).value_or(vertex.pos.y);
        }
        vertex.windowId = std::bit_cast<std::uint32_t>(height);
    }
}

}
