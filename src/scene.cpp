#include "scene.hpp"

#include "gen/facade.hpp"
#include "gen/windows.hpp"

#include <cmath>

namespace {

Vertex vert(glm::vec3 p, glm::vec3 n, glm::vec2 uv, const Surface& s) {
    return {p, n, uv, s.tint, static_cast<std::uint32_t>(s.material), 0};
}

// UV sphere with smooth normals; uv is longitude/latitude arc length in metres.
// A sphere (halfCylinder 0) or a vertical capsule: hemispheres halfCylinder above and below c.
void addSphere(std::vector<Vertex>& out, glm::vec3 c, float r, const Surface& s,
               float halfCylinder = 0.0f) {
    constexpr int kSlices = 32, kStacks = 16;
    constexpr float kPi = 3.14159265f;
    auto at = [&](int slice, int stack) {
        const bool lower = stack > kStacks / 2;  // the equator ring is there twice
        if (lower) --stack;
        const float theta = float(stack) / kStacks * kPi;  // from +Y down
        const float phi = float(slice) / kSlices * 2.0f * kPi;
        const glm::vec3 n(std::sin(theta) * std::cos(phi), std::cos(theta),
                          -std::sin(theta) * std::sin(phi));
        const glm::vec3 centre = c + glm::vec3(0.0f, lower ? -halfCylinder : halfCylinder, 0.0f);
        return vert(centre + r * n, n, {phi * r, (kPi - theta) * r + (lower ? 0.0f : 2.0f * halfCylinder)}, s);
    };
    for (int st = 0; st < kStacks + 1; ++st) {
        for (int sl = 0; sl < kSlices; ++sl) {
            const Vertex q[4] = {at(sl, st), at(sl, st + 1), at(sl + 1, st + 1), at(sl + 1, st)};
            for (int i : {0, 1, 2, 0, 2, 3}) out.push_back(q[i]);
        }
    }
}

}  // namespace

void addQuad(std::vector<Vertex>& out, glm::vec3 c, glm::vec3 u, glm::vec3 v, const Surface& s) {
    const glm::vec3 n = glm::normalize(glm::cross(u, v));
    const glm::vec3 p[4] = {c - u - v, c + u - v, c + u + v, c - u + v};
    const float lu = 2.0f * glm::length(u), lv = 2.0f * glm::length(v);
    const glm::vec2 uv[4] = {{0, 0}, {lu, 0}, {lu, lv}, {0, lv}};
    for (int i : {0, 1, 2, 0, 2, 3}) out.push_back(vert(p[i], n, uv[i], s));
}

void addBox(std::vector<Vertex>& out, glm::vec3 c, glm::vec3 h, const Surface& s, bool bottom) {
    const glm::vec3 x{h.x, 0, 0}, y{0, h.y, 0}, z{0, 0, h.z};
    addQuad(out, c + x, -z, y, s);  // +X
    addQuad(out, c - x, z, y, s);   // -X
    addQuad(out, c + y, z, x, s);   // +Y
    if (bottom) addQuad(out, c - y, x, z, s);  // -Y
    addQuad(out, c + z, x, y, s);   // +Z
    addQuad(out, c - z, -x, y, s);  // -Z
}

std::vector<Vertex> buildFigure() {
    std::vector<Vertex> v;
    addSphere(v, {0.0f, 0.9f, 0.0f}, 0.3f, {Material::TrimPaint, {0.85f, 0.4f, 0.12f}}, 0.6f);
    addBox(v, {0.0f, 1.45f, -0.3f}, {0.09f, 0.06f, 0.08f}, {Material::TrimPaint, {0.1f, 0.1f, 0.12f}});
    return v;
}

std::vector<Vertex> buildTestScene() {
    std::vector<Vertex> v;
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
    gen::buildWindowShowcase(v, kWindowShowcaseZ);
    gen::buildFacadeShowcase(v);
    return v;
}
