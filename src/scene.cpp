#include "scene.hpp"

#include <cmath>

namespace {

struct Surface {
    Material material;
    glm::vec3 tint{1.0f};
};

Vertex vert(glm::vec3 p, glm::vec3 n, glm::vec2 uv, const Surface& s) {
    return {p, n, uv, s.tint, static_cast<std::uint32_t>(s.material)};
}

// One quad centred at c spanning ±u, ±v. Counter-clockwise seen from n = u×v.
// uv runs from (0, 0) at c - u - v along u and v, in metres.
void addQuad(std::vector<Vertex>& out, glm::vec3 c, glm::vec3 u, glm::vec3 v, const Surface& s) {
    const glm::vec3 n = glm::normalize(glm::cross(u, v));
    const glm::vec3 p[4] = {c - u - v, c + u - v, c + u + v, c - u + v};
    const float lu = 2.0f * glm::length(u), lv = 2.0f * glm::length(v);
    const glm::vec2 uv[4] = {{0, 0}, {lu, 0}, {lu, lv}, {0, lv}};
    for (int i : {0, 1, 2, 0, 2, 3}) out.push_back(vert(p[i], n, uv[i], s));
}

// Axis-aligned box from its centre and half extents. Side faces have uv v pointing up.
void addBox(std::vector<Vertex>& out, glm::vec3 c, glm::vec3 h, const Surface& s) {
    const glm::vec3 x{h.x, 0, 0}, y{0, h.y, 0}, z{0, 0, h.z};
    addQuad(out, c + x, -z, y, s);  // +X
    addQuad(out, c - x, z, y, s);   // -X
    addQuad(out, c + y, z, x, s);   // +Y
    addQuad(out, c - y, x, z, s);   // -Y
    addQuad(out, c + z, x, y, s);   // +Z
    addQuad(out, c - z, -x, y, s);  // -Z
}

// UV sphere with smooth normals; uv is longitude/latitude arc length in metres.
void addSphere(std::vector<Vertex>& out, glm::vec3 c, float r, const Surface& s) {
    constexpr int kSlices = 32, kStacks = 16;
    constexpr float kPi = 3.14159265f;
    auto at = [&](int slice, int stack) {
        const float theta = float(stack) / kStacks * kPi;  // from +Y down
        const float phi = float(slice) / kSlices * 2.0f * kPi;
        const glm::vec3 n(std::sin(theta) * std::cos(phi), std::cos(theta),
                          -std::sin(theta) * std::sin(phi));
        return vert(c + r * n, n, {phi * r, (kPi - theta) * r}, s);
    };
    for (int st = 0; st < kStacks; ++st) {
        for (int sl = 0; sl < kSlices; ++sl) {
            const Vertex q[4] = {at(sl, st), at(sl, st + 1), at(sl + 1, st + 1), at(sl + 1, st)};
            for (int i : {0, 1, 2, 0, 2, 3}) out.push_back(q[i]);
        }
    }
}

}  // namespace

std::vector<Vertex> buildTestScene() {
    std::vector<Vertex> v;
    // Ground reaches past the 5 km far plane so the horizon is fog, not an edge.
    addQuad(v, {0, 0, 0}, {0, 0, 6000}, {6000, 0, 0}, {Material::Ground});
    addBox(v, {0, 4, 0}, {4, 4, 4}, {Material::Brick});            // one 8 m tile
    addBox(v, {10, 1, 6}, {1, 1, 1}, {Material::Concrete});        // 2 m scale reference

    // Material test row: a 2 m panel (exactly one texture repeat on its front) per material,
    // with a sphere of the same material in front. Paints get a tint to show it works.
    for (int i = 0; i < kMaterialCount; ++i) {
        const auto m = static_cast<Material>(i);
        glm::vec3 tint(1.0f);
        if (m == Material::Clapboard) tint = {0.70f, 0.82f, 0.95f};
        if (m == Material::StandingSeam) tint = {0.45f, 0.62f, 0.52f};
        const float x = -12.5f + 2.5f * float(i);
        addBox(v, {x, 1.0f, 14.0f}, {1.0f, 1.0f, 0.1f}, {m, tint});
        addSphere(v, {x, 0.7f, 16.5f}, 0.7f, {m, tint});
    }

    // Fog markers: 20 m pillars fanning out across the default view, 60 m to 3.2 km away.
    float d = 60.0f, angle = 0.25f;  // radians from +X toward -Z
    for (int i = 0; i < 7; ++i, d *= 1.95f, angle += 0.12f) {
        const glm::vec3 at{std::cos(angle) * d, 10.0f, -std::sin(angle) * d};
        addBox(v, at, {4, 10, 4}, {Material::Concrete});
    }
    return v;
}
