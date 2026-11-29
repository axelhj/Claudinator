#include "gen/news.hpp"

#include "mesh.hpp"

#include <cmath>

namespace gen {

namespace {

constexpr float kParapet = 0.9f, kWall = 0.3f;

// The station in its frame: x along the street (right), z to the front, y up from its base.
void build(MeshBuilder& m, const town::Station& s, int lod) {
    const float hw = float(s.halfW), hd = float(s.halfD), h = float(town::Station::kHeight);
    m.surface = Surface{Material::Brick, {0.62f, 0.36f, 0.3f}};
    m.box({0.0f, h * 0.5f - 0.5f, 0.0f}, {hw, h * 0.5f + 0.5f, hd});  // from below the ground
    // Glass bands, a little proud of the brick, one per floor on every side.
    m.surface = Surface{Material::Glass, {0.3f, 0.36f, 0.42f}};
    for (const float y : {1.7f, 5.6f}) {
        const float top = y == 1.7f ? 2.0f : 1.6f;
        m.box({0.0f, y, hd + 0.03f}, {hw - 1.0f, top * 0.5f, 0.05f});
        m.box({0.0f, y, -hd - 0.03f}, {hw - 1.0f, top * 0.5f, 0.05f});
        for (const float x : {-1.0f, 1.0f}) m.box({x * (hw + 0.03f), y, 0.0f}, {0.05f, top * 0.5f, hd - 1.0f});
    }
    // The front door: glass in a dark frame, an awning over it.
    m.surface = Surface{Material::Aluminum, {0.15f, 0.15f, 0.16f}};
    m.box({0.0f, 1.3f, hd + 0.08f}, {1.4f, 1.3f, 0.08f});
    m.surface = Surface{Material::Glass, {0.35f, 0.42f, 0.48f}};
    m.box({0.0f, 1.2f, hd + 0.14f}, {1.2f, 1.15f, 0.04f});
    m.surface = Surface{Material::TrimPaint, {0.72f, 0.1f, 0.08f}};
    m.box({0.0f, 2.85f, hd + 0.9f}, {2.0f, 0.1f, 0.9f});
    m.box({0.0f, h - 0.75f, 0.0f}, {hw + 0.06f, 0.45f, hd + 0.06f});  // the red band
    m.surface = Surface{Material::TrimPaint, {0.92f, 0.92f, 0.9f}};
    const float t = kWall, py = h + kParapet * 0.5f;  // the parapet, its cap a little proud
    for (const float z : {-1.0f, 1.0f}) m.box({0.0f, py, z * (hd - t * 0.5f + 0.05f)}, {hw + 0.05f, kParapet * 0.5f, t * 0.5f + 0.05f});
    for (const float x : {-1.0f, 1.0f}) m.box({x * (hw - t * 0.5f + 0.05f), py, 0.0f}, {t * 0.5f + 0.05f, kParapet * 0.5f, hd - t});
    // The roof: the pad's dark disc, its white ring and H.
    const glm::vec3 pad(0.0f, h, -0.5f);
    m.surface = Surface{Material::Asphalt, {0.2f, 0.2f, 0.21f}};
    m.cylinder(pad, 6.0f, 0.04f, lod < 2 ? 32 : 12);
    if (lod < 2) {
        m.surface = Surface{Material::TrimPaint, {0.95f, 0.95f, 0.93f}};
        for (int i = 0; i < 32; ++i) {  // the ring: 32 short boards
            const float a = 6.2831853f * (float(i) + 0.5f) / 32.0f, r = 5.5f;
            const glm::vec3 c = pad + glm::vec3(r * std::cos(a), 0.06f, r * std::sin(a));
            const glm::vec3 t(-std::sin(a) * 0.56f, 0.0f, std::cos(a) * 0.56f), n(std::cos(a) * 0.2f, 0.0f, std::sin(a) * 0.2f);
            m.beam(c - t - n, c + t - n, n * 2.0f, glm::vec3(0.0f, 0.02f, 0.0f));
        }
        for (const float x : {-1.0f, 1.0f}) m.box(pad + glm::vec3(x * 1.4f, 0.06f, 0.0f), {0.3f, 0.02f, 2.2f});
        m.box(pad + glm::vec3(0.0f, 0.06f, 0.0f), {1.1f, 0.02f, 0.3f});
    }
    // The stair hut (its door towards the pad) and the aerial.
    const glm::vec3 hut(hw - 2.0f, h, -hd + 2.0f);
    m.surface = Surface{Material::Brick, {0.62f, 0.36f, 0.3f}};
    m.box(hut + glm::vec3(0.0f, 1.35f, 0.0f), {1.3f, 1.35f, 1.3f});
    m.surface = Surface{Material::TrimPaint, {0.92f, 0.92f, 0.9f}};
    m.box(hut + glm::vec3(0.0f, 2.75f, 0.0f), {1.45f, 0.08f, 1.45f});
    m.surface = Surface{Material::Aluminum, {0.2f, 0.2f, 0.22f}};
    m.box(hut + glm::vec3(0.0f, 1.05f, 1.32f), {0.5f, 1.05f, 0.04f});
    const glm::vec3 mast(-hw + 1.2f, h, -hd + 1.2f);
    m.surface = Surface{Material::Aluminum, {0.75f, 0.75f, 0.77f}};
    m.cylinder(mast, 0.12f, 14.0f, 6);
    if (lod < 2)
        for (const float y : {6.0f, 10.0f, 13.0f}) m.box(mast + glm::vec3(0.0f, y, 0.0f), {0.6f, 0.03f, 0.03f});
    m.surface = Surface{Material::TrimPaint, {0.8f, 0.1f, 0.08f}};
    m.box(mast + glm::vec3(0.0f, 14.1f, 0.0f), {0.15f, 0.15f, 0.15f});
}

bool owns(const town::Station& s, grid::CellCoord cell) { return grid::cellAt(s.centre.x, s.centre.y) == cell; }

}  // namespace

void addStation(std::vector<Vertex>& out, const town::Plan& plan, grid::CellCoord cell, int lod) {
    const auto& s = plan.station();
    if (!s || !owns(*s, cell)) return;
    const std::size_t first = out.size();
    MeshBuilder m(out);
    build(m, *s, lod);
    const glm::dvec2 origin = grid::cellOrigin(cell), r = s->right(), f = s->front;
    for (std::size_t i = first; i < out.size(); ++i) {  // a proper turn: x -> right, z -> front
        const glm::vec3 q = out[i].pos, n = out[i].normal;
        const glm::dvec2 p = s->centre + r * double(q.x) + f * double(q.z) - origin;
        out[i].pos = {float(p.x), float(s->base) + q.y, float(p.y)};
        const glm::dvec2 nn = r * double(n.x) + f * double(n.z);
        out[i].normal = {float(nn.x), n.y, float(nn.y)};
    }
}

void stationBoxes(std::vector<ColliderBox>& out, const town::Plan& plan, grid::CellCoord cell) {
    const auto& s = plan.station();
    if (!s || !owns(*s, cell)) return;
    const glm::dvec2 origin = grid::cellOrigin(cell);
    const glm::vec2 forward(s->front);
    // A box in the frame: centre (x, y up from the base, z), half extents (right, up, front).
    const auto add = [&](glm::vec3 c, glm::vec3 h) {
        const glm::dvec2 p = s->at(c.x, c.z) - origin;
        out.push_back({{float(p.x), float(s->base) + c.y, float(p.y)}, h, forward});
    };
    const float hw = float(s->halfW), hd = float(s->halfD), h = float(town::Station::kHeight), t = kWall;
    add({0.0f, h * 0.5f - 0.5f, 0.0f}, {hw, h * 0.5f + 0.5f, hd});
    add({0.0f, h + kParapet * 0.5f, hd - t * 0.5f}, {hw, kParapet * 0.5f, t * 0.5f});
    add({0.0f, h + kParapet * 0.5f, -hd + t * 0.5f}, {hw, kParapet * 0.5f, t * 0.5f});
    for (const float x : {-1.0f, 1.0f}) add({x * (hw - t * 0.5f), h + kParapet * 0.5f, 0.0f}, {t * 0.5f, kParapet * 0.5f, hd});
    add({hw - 2.0f, h + 1.4f, -hd + 2.0f}, {1.3f, 1.4f, 1.3f});
    add({-hw + 1.2f, h + 2.0f, -hd + 1.2f}, {0.15f, 2.0f, 0.15f});
}

}  // namespace gen
