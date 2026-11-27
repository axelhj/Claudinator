#include "gen/bush.hpp"

#include "gen/plant_parts.hpp"
#include "rng.hpp"

#include <array>
#include <cmath>

namespace gen {

using namespace plant;

namespace {

constexpr float kPi = 3.14159265f;

std::vector<Cluster> bushClusters(Rng& r, float& size) {
    size = r.uniform(0.5f, 0.85f);
    const int n = r.range(3, 5);
    std::vector<Cluster> out;
    for (int k = 0; k < n; ++k) {
        const float a = r.uniform(0.0f, 2.0f * kPi), d = size * r.uniform(0.0f, 0.8f);
        const float rk = size * r.uniform(0.6f, 0.9f);
        out.push_back({{std::cos(a) * d, rk * 0.8f, std::sin(a) * d}, {rk, rk * 0.85f, rk}});
    }
    return out;
}

// A few twigs from the root up into each cluster (seen through the gaps between the leaves).
void twigs(std::vector<Vertex>& v, const std::vector<Cluster>& clusters, Rng& r) {
    const Brush bark{Material::Bark, {0.9f, 0.8f, 0.7f}, 0};
    for (const Cluster& c : clusters)
        for (int k = 0; k < 2; ++k) {
            const glm::vec3 base(r.uniform(-0.1f, 0.1f), -0.05f, r.uniform(-0.1f, 0.1f));
            const glm::vec3 tip = c.centre + randomDir(r) * c.radii * 0.7f;
            tube(v, base, tip, 0.025f, 0.008f, 3, bark);
        }
}

}  // namespace

std::vector<Vertex> roundBush(std::uint64_t seed, int lod) {
    if (lod > 0) return {};
    Rng r(seed);
    float size = 0.0f;
    const std::vector<Cluster> clusters = bushClusters(r, size);
    std::vector<Vertex> v;
    twigs(v, clusters, r);
    addCrown(v, clusters, {0.0f, size * 0.4f, 0.0f}, lod, seed, {kBroadleaf, {0.9f, 1.0f, 0.8f}, 16, 1.25f, 0.5f});
    return v;
}

std::vector<Vertex> azalea(std::uint64_t seed, int lod) {
    if (lod > 0) return {};
    Rng r(seed);
    float size = 0.0f;
    const std::vector<Cluster> clusters = bushClusters(r, size);
    const glm::vec3 shadeCentre(0.0f, size * 0.4f, 0.0f);
    std::vector<Vertex> v;
    twigs(v, clusters, r);
    addCrown(v, clusters, shadeCentre, lod, seed, {kBroadleaf, {0.8f, 0.9f, 0.7f}, 12, 1.25f, 0.5f});
    // Blossoms on the outside of each cluster (linear albedo).
    constexpr std::array<glm::vec3, 4> kColours{{{0.75f, 0.22f, 0.4f},
                                                 {0.8f, 0.78f, 0.74f},
                                                 {0.62f, 0.05f, 0.07f},
                                                 {0.58f, 0.09f, 0.42f}}};
    const glm::vec3 colour = kColours[r.below(4)];
    Rng f(rng::hash(seed, 9));
    for (const Cluster& c : clusters)
        leafCards(v, c.centre, c.radii * 1.02f, 12, (c.radii.x + c.radii.y) * 0.6f, f,
                  shadeCentre, {Material::Leaves, colour * f.uniform(0.85f, 1.1f), kFlowers});
    return v;
}

std::vector<Vertex> palmetto(std::uint64_t seed, int lod) {
    if (lod > 0) return {};
    Rng r(seed);
    std::vector<Vertex> v;
    const int stalks = r.range(7, 11);
    for (int k = 0; k < stalks; ++k) {
        const float a = 2.0f * kPi * (float(k) + r.uniform(-0.3f, 0.3f)) / float(stalks);
        const float e = r.uniform(0.55f, 1.25f), len = r.uniform(0.5f, 1.0f);
        const glm::vec3 h(std::cos(a), 0.0f, std::sin(a));
        const glm::vec3 dir = h * std::cos(e) + glm::vec3(0, std::sin(e), 0);
        const glm::vec3 tip = dir * len;
        tube(v, {0, -0.1f, 0}, tip, 0.02f, 0.012f, 3, {Material::Bark, {1.2f, 1.1f, 0.8f}, 0});
        // The fan: bottom middle on the stalk tip, spreading along the stalk, tipped back a
        // little towards the sky.
        const float size = r.uniform(0.9f, 1.25f);
        const glm::vec3 right = glm::normalize(glm::cross(dir, glm::vec3(0, 1, 0))) * (size * 0.5f);
        const glm::vec3 up = glm::normalize(dir + glm::vec3(0, 0.35f, 0)) * size;
        const glm::vec3 n = glm::normalize(glm::cross(right, up) + glm::vec3(0, 0.5f, 0));
        const Brush b{Material::Leaves, glm::vec3(1.0f, 1.12f, 0.85f) * r.uniform(0.85f, 1.1f),
                      kFan | (std::uint32_t(r.below(1u << 20)) << 8)};
        const glm::vec3 q[4] = {tip - right, tip + right, tip + right + up, tip - right + up};
        const glm::vec2 t[4] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
        for (int i : {0, 1, 2, 0, 2, 3}) vertex(v, q[i], n, t[i], b);
    }
    return v;
}

std::vector<Vertex> grassTuft(std::uint64_t seed, int lod) {
    if (lod > 0) return {};
    Rng r(seed);
    std::vector<Vertex> v;
    const float a0 = r.uniform(0.0f, kPi);
    for (int k = 0; k < 3; ++k) {
        const float a = a0 + float(k) * kPi / 3.0f, w = r.uniform(0.45f, 0.55f), h = r.uniform(0.3f, 0.42f);
        const glm::vec3 side(std::cos(a) * w, 0.0f, std::sin(a) * w);
        const glm::vec3 out = glm::normalize(glm::cross(side, glm::vec3(0, 1, 0)));
        // Lit like the ground it stands on, a little towards each face.
        const glm::vec3 n = glm::normalize(glm::vec3(0, 1, 0) + 0.3f * out);
        const Brush b{Material::Leaves, {1.55f, 1.35f, 1.45f}, kBlades | (std::uint32_t(r.below(1u << 20)) << 8)};
        const glm::vec3 lo(0, -0.05f, 0), hi(0, h, 0);
        const glm::vec3 q[4] = {lo - side, lo + side, hi + side, hi - side};
        const glm::vec2 t[4] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
        for (int i : {0, 1, 2, 0, 2, 3}) vertex(v, q[i], n, t[i], b);
    }
    return v;
}

}  // namespace gen
