#include "gen/plant_parts.hpp"

#include <array>
#include <cmath>
#include <utility>

namespace gen::plant {
namespace {

constexpr float kPi = 3.14159265f;

// Any unit vector perpendicular to d.
glm::vec3 perpendicular(glm::vec3 d) {
    const glm::vec3 a = std::abs(d.y) < 0.9f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
    return glm::normalize(glm::cross(a, d));
}

glm::vec3 shade(glm::vec3 p, glm::vec3 c, glm::vec3 r, glm::vec3 shadeCentre) {
    const glm::vec3 own = (p - c) / r, whole = p - shadeCentre;
    const float l = glm::length(whole);
    return glm::normalize(glm::normalize(own) + (l > 1e-4f ? whole / l : glm::vec3(0, 1, 0)) +
                          glm::vec3(0, 0.25f, 0));
}

// Unit icosphere: triangles (counter-clockwise from outside) split `detail` times.
std::vector<std::array<glm::vec3, 3>> icosphere(int detail) {
    const float t = (1.0f + std::sqrt(5.0f)) * 0.5f;
    std::vector<glm::vec3> v{{-1, t, 0}, {1, t, 0},  {-1, -t, 0}, {1, -t, 0},
                             {0, -1, t}, {0, 1, t},  {0, -1, -t}, {0, 1, -t},
                             {t, 0, -1}, {t, 0, 1},  {-t, 0, -1}, {-t, 0, 1}};
    for (glm::vec3& p : v) p = glm::normalize(p);
    const int f[20][3] = {{0, 11, 5}, {0, 5, 1},  {0, 1, 7},   {0, 7, 10}, {0, 10, 11},
                          {1, 5, 9},  {5, 11, 4}, {11, 10, 2}, {10, 7, 6}, {7, 1, 8},
                          {3, 9, 4},  {3, 4, 2},  {3, 2, 6},   {3, 6, 8},  {3, 8, 9},
                          {4, 9, 5},  {2, 4, 11}, {6, 2, 10},  {8, 6, 7},  {9, 8, 1}};
    std::vector<std::array<glm::vec3, 3>> tris;
    for (const auto& k : f) tris.push_back({v[k[0]], v[k[1]], v[k[2]]});
    for (int d = 0; d < detail; ++d) {
        std::vector<std::array<glm::vec3, 3>> next;
        for (const auto& [a, b, c] : tris) {
            const glm::vec3 ab = glm::normalize(a + b), bc = glm::normalize(b + c),
                            ca = glm::normalize(c + a);
            next.push_back({a, ab, ca});
            next.push_back({b, bc, ab});
            next.push_back({c, ca, bc});
            next.push_back({ab, bc, ca});
        }
        tris = std::move(next);
    }
    return tris;
}

// Lump of a unit direction: smooth, from a few random bumps (same for shared vertices).
float lumpAt(glm::vec3 d, const std::array<glm::vec4, 6>& bumps) {
    float s = 0.0f;
    for (const glm::vec4& b : bumps) s += b.w * std::max(glm::dot(d, glm::vec3(b)) - 0.3f, 0.0f);
    return s;
}

}  // namespace

void vertex(std::vector<Vertex>& out, glm::vec3 p, glm::vec3 n, glm::vec2 uv, const Brush& b) {
    out.push_back({p, n, uv, b.tint, static_cast<std::uint32_t>(b.material), b.id});
}

glm::vec3 randomDir(Rng& rng) {
    const float z = rng.uniform(-1.0f, 1.0f), a = rng.uniform(0.0f, 2.0f * kPi);
    const float s = std::sqrt(std::max(1.0f - z * z, 0.0f));
    return {s * std::cos(a), z, s * std::sin(a)};
}

void tube(std::vector<Vertex>& out, glm::vec3 a, glm::vec3 b, float ra, float rb, int sides,
          const Brush& br, float v0) {
    const glm::vec3 d = b - a;
    const float len = glm::length(d);
    if (len < 1e-4f) return;
    const glm::vec3 axis = d / len, x = perpendicular(axis), y = glm::cross(axis, x);
    const float slope = (ra - rb) / len;  // normals lean out along a taper
    auto ring = [&](int i) {
        const float t = 2.0f * kPi * float(i) / float(sides);
        return std::cos(t) * x + std::sin(t) * y;
    };
    for (int i = 0; i < sides; ++i) {
        const glm::vec3 r0 = ring(i), r1 = ring(i + 1);
        const glm::vec3 n0 = glm::normalize(r0 + axis * slope), n1 = glm::normalize(r1 + axis * slope);
        const float u0 = ra * 2.0f * kPi * float(i) / float(sides);
        const float u1 = ra * 2.0f * kPi * float(i + 1) / float(sides);
        const glm::vec3 p0 = a + r0 * ra, p1 = a + r1 * ra, q0 = b + r0 * rb, q1 = b + r1 * rb;
        // Counter-clockwise from outside: (p1 - p0) x (q1 - p0) points away from the axis.
        vertex(out, p0, n0, {u0, v0}, br);
        vertex(out, p1, n1, {u1, v0}, br);
        vertex(out, q1, n1, {u1, v0 + len}, br);
        vertex(out, p0, n0, {u0, v0}, br);
        vertex(out, q1, n1, {u1, v0 + len}, br);
        vertex(out, q0, n0, {u0, v0 + len}, br);
    }
}

void blob(std::vector<Vertex>& out, glm::vec3 c, glm::vec3 r, int detail, float lump, Rng& rng,
          glm::vec3 shadeCentre, const Brush& b, float uvScale) {
    std::array<glm::vec4, 6> bumps;
    for (glm::vec4& k : bumps) k = glm::vec4(randomDir(rng), rng.uniform(0.5f, 1.0f) * lump);
    for (const auto& tri : icosphere(detail))
        for (const glm::vec3& d : tri) {
            const glm::vec3 p = c + d * r * (1.0f - 0.5f * lump + lumpAt(d, bumps));
            vertex(out, p, shade(p, c, r, shadeCentre), glm::vec2(p.x + p.z, p.y) * uvScale, b);
        }
}

void shell(std::vector<Vertex>& out, glm::vec3 c, glm::vec3 r, int detail, float lump, Rng& rng,
           glm::vec3 shadeCentre, const Brush& b) {
    std::array<glm::vec4, 6> bumps;
    for (glm::vec4& k : bumps) k = glm::vec4(randomDir(rng), rng.uniform(0.5f, 1.0f) * lump);
    Brush leaves = b;
    leaves.id = b.id | (std::uint32_t(rng.below(1u << 20)) << 8);
    for (const auto& tri : icosphere(detail)) {
        glm::vec3 p[3];
        for (int i = 0; i < 3; ++i) p[i] = c + tri[std::size_t(i)] * r * (1.0f - 0.5f * lump + lumpAt(tri[std::size_t(i)], bumps));
        const glm::vec3 n = glm::abs(glm::cross(p[1] - p[0], p[2] - p[0]));
        for (int i = 0; i < 3; ++i) {
            const glm::vec3 q = p[i] * kShellCells;
            const glm::vec2 uv = n.y >= n.x && n.y >= n.z ? glm::vec2(q.x, q.z)
                                 : n.x >= n.z             ? glm::vec2(q.z, q.y)
                                                          : glm::vec2(q.x, q.y);
            vertex(out, p[i], shade(p[i], c, r, shadeCentre), uv, leaves);
        }
    }
}

void leafCards(std::vector<Vertex>& out, glm::vec3 c, glm::vec3 r, int count, float size,
               Rng& rng, glm::vec3 shadeCentre, const Brush& b) {
    const float h = size * 0.5f;
    for (int k = 0; k < count; ++k) {
        const glm::vec3 d = randomDir(rng);
        const glm::vec3 p = c + d * r * rng.uniform(0.55f, 1.0f);
        // Mostly facing out from the centre, tilted at random, turned about that axis.
        const glm::vec3 n = glm::normalize(d + randomDir(rng) * 0.8f);
        const glm::vec3 u0 = perpendicular(n), v0 = glm::cross(n, u0);
        const float a = rng.uniform(0.0f, 2.0f * kPi);
        const glm::vec3 u = (std::cos(a) * u0 + std::sin(a) * v0) * h;
        const glm::vec3 v = glm::cross(n, u);
        Brush card = b;
        card.id = b.id | (std::uint32_t(rng.below(1u << 20)) << 8);
        const glm::vec3 q[4] = {p - u - v, p + u - v, p + u + v, p - u + v};
        const glm::vec2 t[4] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
        for (int i : {0, 1, 2, 0, 2, 3}) vertex(out, q[i], shade(q[i], c, r, shadeCentre), t[i], card);
    }
}

void surfaceCards(std::vector<Vertex>& out, glm::vec3 c, glm::vec3 r, int count, float size,
                  Rng& rng, glm::vec3 shadeCentre, const Brush& b) {
    const float h = size * 0.5f;
    for (int k = 0; k < count; ++k) {
        const glm::vec3 d = randomDir(rng);
        const glm::vec3 p = c + d * r * rng.uniform(0.8f, 1.05f);
        const glm::vec3 n = glm::normalize(d + randomDir(rng) * 0.6f);
        const glm::vec3 u0 = perpendicular(n), v0 = glm::cross(n, u0);
        const float a = rng.uniform(0.0f, 2.0f * kPi);
        const glm::vec3 u = (std::cos(a) * u0 + std::sin(a) * v0) * h;
        const glm::vec3 v = glm::cross(n, u);
        Brush card = b;
        card.id = b.id | (std::uint32_t(rng.below(1u << 20)) << 8);
        card.tint = b.tint * rng.uniform(0.85f, 1.15f);
        const glm::vec3 q[4] = {p - u - v, p + u - v, p + u + v, p - u + v};
        const glm::vec2 t[4] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
        for (int i : {0, 1, 2, 0, 2, 3}) vertex(out, q[i], shade(q[i], c, r, shadeCentre), t[i], card);
    }
}

void knot(std::vector<Vertex>& out, glm::vec3 c, float radius, const Brush& bark) {
    Rng none(0);
    blob(out, c, glm::vec3(radius), 1, 0.0f, none, c, bark);
}

void addCrown(std::vector<Vertex>& v, const std::vector<Cluster>& clusters, glm::vec3 shadeCentre,
              int lod, std::uint64_t seed, const Leafy& leafy) {
    Rng r(rng::hash(seed, 1));
    for (std::size_t k = 0; k < clusters.size(); ++k) {
        const Cluster& c = clusters[k];
        const glm::vec3 tint = leafy.tint * r.uniform(0.8f, 1.15f);
        Rng shape(rng::hash(seed, 2, int(k)));
        if (lod > 0) {
            blob(v, c.centre, c.radii, 0, leafy.lump, shape, shadeCentre, {Material::Leaves, tint * 0.9f, kSolid}, 0.2f);
            continue;
        }
        // A small dark core, the leaf shell round it, cards on the shell.
        blob(v, c.centre, c.radii * 0.5f, 1, leafy.lump, shape, shadeCentre,
             {Material::Leaves, tint * 0.35f, kSolid}, 0.2f);
        shell(v, c.centre, c.radii * 0.92f, 1, leafy.lump, shape, shadeCentre, {Material::Leaves, tint * 0.9f, kLeafShell});
        const float mean = (c.radii.x + c.radii.y + c.radii.z) / 3.0f;
        surfaceCards(v, c.centre, c.radii, leafy.cards / 2, mean * leafy.cardSize, shape, shadeCentre,
                     {Material::Leaves, tint, leafy.pattern});
    }
}

}  // namespace gen::plant
