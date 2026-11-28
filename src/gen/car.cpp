#include "gen/car.hpp"

#include "mesh.hpp"

#include <cmath>
#include <numbers>

namespace gen {

namespace {

using Profile = std::vector<glm::vec2>;  // convex, side view: (z along the car, y up)

struct Shape {
    float length, width;
    float wheelR, wheelbase;  // wheel radius, axle spacing
    Profile body;             // lower body
    Profile cabin;            // glasshouse
    float cabinInset;         // its sides stand this far inside the body
    float bedFrom = 0.0f, bedTo = 0.0f;  // pickup: open bed between these z (0 = none)
};

Shape shapeOf(Model m) {
    switch (m) {
        case Model::Hatchback:
            return {4.0f, 1.75f, 0.31f, 2.5f,
                    {{-2.0f, 0.3f}, {2.0f, 0.3f}, {2.0f, 0.62f}, {1.75f, 0.84f}, {-1.95f, 0.9f}, {-2.0f, 0.7f}},
                    {{-1.95f, 0.88f}, {0.75f, 0.86f}, {-0.05f, 1.46f}, {-1.75f, 1.48f}}, 0.1f};
        case Model::Pickup:
            return {5.3f, 1.95f, 0.38f, 3.2f,
                    {{-2.65f, 0.42f}, {2.65f, 0.42f}, {2.65f, 0.85f}, {2.4f, 1.12f}, {-2.65f, 1.12f}},
                    {{-0.6f, 1.1f}, {1.05f, 1.1f}, {0.5f, 1.84f}, {-0.55f, 1.86f}}, 0.08f,
                    -2.6f, -0.65f};
        case Model::Van:
            return {5.0f, 1.95f, 0.34f, 3.0f,
                    {{-2.5f, 0.35f}, {2.5f, 0.35f}, {2.5f, 0.9f}, {2.1f, 1.25f}, {-2.5f, 1.25f}},
                    {{-2.45f, 1.2f}, {2.12f, 1.2f}, {1.35f, 2.0f}, {-2.4f, 2.05f}}, 0.02f};
        default:  // Sedan
            return {4.7f, 1.8f, 0.33f, 2.75f,
                    {{-2.35f, 0.3f}, {2.35f, 0.3f}, {2.35f, 0.62f}, {2.1f, 0.82f}, {-2.2f, 0.88f}, {-2.35f, 0.66f}},
                    {{-1.45f, 0.86f}, {0.85f, 0.84f}, {0.05f, 1.42f}, {-0.95f, 1.44f}}, 0.1f};
    }
}

// Convex polygon (any winding) emitted so its normal points along `out`.
void cap(MeshBuilder& m, const std::vector<glm::vec3>& pts, glm::vec3 out) {
    const glm::vec3 n = glm::cross(pts[1] - pts[0], pts[2] - pts[0]);
    const bool flip = glm::dot(n, out) < 0.0f;
    for (std::size_t i = 1; i + 1 < pts.size(); ++i) {
        const glm::vec3 a = pts[0], b = pts[flip ? i + 1 : i], c = pts[flip ? i : i + 1];
        m.tri(a, b, c, {a.z, a.y}, {b.z, b.y}, {c.z, c.y});
    }
}

// The profile extruded across x0..x1: side caps with `sides`, the band round it with `band`.
// `bandFor(i)` may pick a surface per edge (i to i + 1).
template <class BandFor>
void prism(MeshBuilder& m, const Profile& p, float x0, float x1, Surface sides, BandFor bandFor) {
    glm::vec2 c(0.0f);
    for (const glm::vec2& q : p) c += q / float(p.size());
    std::vector<glm::vec3> left, right;
    for (const glm::vec2& q : p) left.push_back({x0, q.y, q.x}), right.push_back({x1, q.y, q.x});
    m.surface = sides;
    cap(m, left, {-1, 0, 0});
    cap(m, right, {1, 0, 0});
    for (std::size_t i = 0; i < p.size(); ++i) {
        const std::size_t j = (i + 1) % p.size();
        const glm::vec2 mid = (p[i] + p[j]) * 0.5f, edge = p[j] - p[i];
        glm::vec2 n(edge.y, -edge.x);
        if (glm::dot(n, mid - c) < 0.0f) n = -n;
        m.surface = bandFor(i);
        cap(m, {left[i], left[j], right[j], right[i]}, {0.0f, n.y, n.x});
    }
}

// Profile shrunk toward its centroid by `d` metres (roughly: for inset glass).
Profile shrink(const Profile& p, float d) {
    glm::vec2 c(0.0f);
    for (const glm::vec2& q : p) c += q / float(p.size());
    Profile out;
    for (const glm::vec2& q : p) out.push_back(q + glm::normalize(c - q) * d);
    return out;
}

Profile circle(glm::vec2 centre, float r, int n) {
    Profile p;
    for (int i = 0; i < n; ++i) {
        const float a = 2.0f * std::numbers::pi_v<float> * (float(i) + 0.5f) / float(n);
        p.push_back(centre + r * glm::vec2(std::cos(a), std::sin(a)));
    }
    return p;
}

const Surface kPaint{Material::CarPaint}, kGlass{Material::Glass, {0.6f, 0.65f, 0.7f}};
const Surface kRubber{Material::Rubber}, kMetal{Material::Aluminum};

constexpr float kWheelInset = 0.13f, kWheelHalfWidth = 0.12f;

// One wheel round (x, y, z) = (centre x, wheelR, axle z): tyre, hub on the outer side.
void addWheel(MeshBuilder& m, const Shape& s, glm::vec3 c, bool outerPlusX) {
    const float x0 = c.x - kWheelHalfWidth, x1 = c.x + kWheelHalfWidth;
    prism(m, circle({c.z, c.y}, s.wheelR, 14), x0, x1, kRubber, [](std::size_t) { return kRubber; });
    const float out = outerPlusX ? x1 + 0.005f : x0 - 0.005f;
    std::vector<glm::vec3> hub;
    for (const glm::vec2& q : circle({c.z, c.y}, s.wheelR * 0.62f, 10)) hub.push_back({out, q.y, q.x});
    m.surface = kMetal;
    cap(m, hub, {outerPlusX ? 1.0f : -1.0f, 0.0f, 0.0f});
}

std::vector<Vertex> build(Model model, int lod, bool wheels);

}  // namespace

CarSpec carSpec(Model m) {
    const Shape s = shapeOf(m);
    const float mass = m == Model::Hatchback ? 1150.0f : m == Model::Sedan || m == Model::Taxi ? 1400.0f : 1900.0f;
    return {s.length, s.width, s.wheelR, s.wheelbase, s.width * 0.5f - kWheelInset,
            kWheelHalfWidth, mass, carHalfExtents(m)};
}

std::vector<Vertex> carMesh(Model model, int lod) { return build(model, lod, true); }
std::vector<Vertex> carBody(Model model) { return build(model, 0, false); }

std::vector<Vertex> carWheel(Model model) {
    std::vector<Vertex> v;
    MeshBuilder m(v);
    const Shape s = shapeOf(model);
    addWheel(m, s, {0.0f, 0.0f, 0.0f}, true);
    return v;
}

glm::vec3 carHalfExtents(Model m) {
    const Shape s = shapeOf(m);
    float top = 0.0f;
    for (const glm::vec2& q : s.cabin) top = std::max(top, q.y);
    if (m == Model::Taxi) top = std::min(s.cabin[2].y, s.cabin[3].y) + 0.21f;  // the sign
    return {s.width * 0.5f, top * 0.5f, s.length * 0.5f};
}

namespace {

std::vector<Vertex> build(Model model, int lod, bool wheels) {
    std::vector<Vertex> v;
    MeshBuilder m(v);
    const Shape s = shapeOf(model);
    const float hw = s.width * 0.5f;
    const auto paint = [](std::size_t) { return kPaint; };

    // Lower body; a pickup's bed is a box cut down to its walls.
    prism(m, s.body, -hw, hw, kPaint, paint);
    if (s.bedTo > s.bedFrom) {  // bed floor and walls above the body top
        const float top = s.body[4].y, wall = 0.45f, t = 0.06f;
        const float zc = (s.bedFrom + s.bedTo) * 0.5f, zh = (s.bedTo - s.bedFrom) * 0.5f;
        m.surface = kPaint;
        m.box({hw - t, top + wall * 0.5f, zc}, {t, wall * 0.5f, zh});
        m.box({-hw + t, top + wall * 0.5f, zc}, {t, wall * 0.5f, zh});
        m.box({0.0f, top + wall * 0.5f, s.bedFrom + t}, {hw, wall * 0.5f, t});
        m.box({0.0f, top + wall * 0.5f, s.bedTo - t}, {hw, wall * 0.5f, t});
    }

    // Glasshouse: glass all round except the roof (the band edge between the top two points).
    const float cx = hw - s.cabinInset;
    const std::size_t roof = 2;  // cabin points: rear-bottom, front-bottom, front-top, rear-top
    if (lod == 0) {
        prism(m, s.cabin, -cx, cx, kPaint, paint);
        // Inset windows: glass a little proud of each painted side, windscreen and back light.
        const Profile g = shrink(s.cabin, 0.07f);
        std::vector<glm::vec3> l, r;
        for (const glm::vec2& q : g) l.push_back({-cx - 0.01f, q.y, q.x}), r.push_back({cx + 0.01f, q.y, q.x});
        m.surface = kGlass;
        cap(m, l, {-1, 0, 0});
        cap(m, r, {1, 0, 0});
        for (const std::size_t i : {std::size_t(1), std::size_t(3)}) {  // front, back
            const glm::vec2 a = s.cabin[i], b = s.cabin[(i + 1) % 4];
            glm::vec2 n = glm::normalize(glm::vec2(b.y - a.y, a.x - b.x));
            if (glm::dot(n, a - (s.cabin[0] + s.cabin[2]) * 0.5f) < 0.0f) n = -n;  // outward
            const glm::vec2 a2 = glm::mix(a, b, 0.06f) + n * 0.01f, b2 = glm::mix(a, b, 0.94f) + n * 0.01f;
            cap(m, {{-cx + 0.08f, a2.y, a2.x}, {cx - 0.08f, a2.y, a2.x}, {cx - 0.08f, b2.y, b2.x},
                    {-cx + 0.08f, b2.y, b2.x}}, {0.0f, n.y, n.x});
        }
    } else {
        prism(m, s.cabin, -cx, cx, kGlass, [&](std::size_t i) { return i == roof ? kPaint : kGlass; });
    }
    if (model == Model::Taxi) {  // the roof sign, lit white, on a dark foot
        const float top = std::min(s.cabin[2].y, s.cabin[3].y), z = (s.cabin[2].x + s.cabin[3].x) * 0.5f;
        m.surface = kRubber;
        m.box({0.0f, top + 0.02f, z}, {0.3f, 0.03f, 0.1f});
        m.surface = Surface{Material::TrimPaint, {0.95f, 0.93f, 0.85f}};
        m.box({0.0f, top + 0.13f, z}, {0.34f, 0.08f, 0.08f});
    }

    // Wheels: discs across the wheel arches, tyre outside, hub inside. Far away one dark box
    // per axle stands in for its two wheels.
    if (lod > 0) {
        m.surface = kRubber;
        for (const float z : {s.wheelbase * 0.5f, -s.wheelbase * 0.5f})
            m.box({0.0f, s.wheelR, z}, {hw - 0.01f, s.wheelR, s.wheelR * 0.85f});
        return v;
    }
    for (const float z : {s.wheelbase * 0.5f, -s.wheelbase * 0.5f})
        for (const float x : {hw - kWheelInset, -hw + kWheelInset})
            if (wheels) addWheel(m, s, {x, s.wheelR, z}, x > 0.0f);

    {  // bumpers, headlights, tail lights
        const float front = s.length * 0.5f, low = s.body[0].y;
        m.surface = kRubber;
        m.box({0.0f, low + 0.1f, front}, {hw - 0.05f, 0.1f, 0.06f});
        m.box({0.0f, low + 0.1f, -front}, {hw - 0.05f, 0.1f, 0.06f});
        const float lightY = s.body[2].y - 0.06f;
        for (const float x : {hw - 0.3f, -hw + 0.3f}) {
            m.surface = kMetal;
            m.box({x, lightY, front + 0.005f}, {0.18f, 0.06f, 0.01f});
            m.surface = Surface{Material::Glass, {0.8f, 0.05f, 0.04f}};
            m.box({x, lightY + 0.04f, -front - 0.005f}, {0.16f, 0.06f, 0.01f});
        }
    }
    return v;
}

}  // namespace
}  // namespace gen
