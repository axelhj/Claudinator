#include "gen/aircraft.hpp"

#include "mesh.hpp"

#include <array>
#include <cmath>
#include <numbers>

namespace gen {

namespace {

using Out = std::vector<Vertex>;
constexpr float kTwoPi = 2.0f * std::numbers::pi_v<float>;

const Surface kWhite{Material::TrimPaint, {0.93f, 0.93f, 0.9f}};
const Surface kRed{Material::TrimPaint, {0.7f, 0.1f, 0.08f}};
const Surface kNavy{Material::TrimPaint, {0.1f, 0.17f, 0.38f}};
const Surface kGrey{Material::TrimPaint, {0.46f, 0.49f, 0.52f}};
const Surface kGlass{Material::Glass, {0.25f, 0.3f, 0.36f}};
const Surface kDark{Material::Rubber, {0.12f, 0.12f, 0.12f}};
const Surface kMetal{Material::Aluminum, {0.6f, 0.6f, 0.62f}};

void push(Out& out, glm::vec3 p, glm::vec3 n, const Surface& s) {
    out.push_back({p, n, {p.z, p.y}, s.tint, std::uint32_t(s.material), 0});
}

// A triangle facing away from `inside`, flat shaded.
void tri(Out& out, glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 inside, const Surface& s) {
    glm::vec3 n = glm::cross(b - a, c - a);
    if (glm::length(n) < 1e-9f) return;
    if (glm::dot(n, (a + b + c) / 3.0f - inside) < 0.0f) std::swap(b, c), n = -n;
    n = glm::normalize(n);
    for (const glm::vec3& p : {a, b, c}) push(out, p, n, s);
}

// A closed six-sided solid: corners 0-3 one end, 4-7 the other, in matching order.
void hexa(Out& out, const std::array<glm::vec3, 8>& c, const Surface& s) {
    glm::vec3 mid(0.0f);
    for (const glm::vec3& p : c) mid += p / 8.0f;
    constexpr int kFaces[6][4] = {{0, 1, 2, 3}, {4, 5, 6, 7}, {0, 1, 5, 4}, {1, 2, 6, 5}, {2, 3, 7, 6}, {3, 0, 4, 7}};
    for (const auto& f : kFaces) {
        tri(out, c[std::size_t(f[0])], c[std::size_t(f[1])], c[std::size_t(f[2])], mid, s);
        tri(out, c[std::size_t(f[0])], c[std::size_t(f[2])], c[std::size_t(f[3])], mid, s);
    }
}

// A wing, tail plane or fin on both sides (fin: x = 0, mirrored = false): root and tip chords
// (front, back z) at their (x, y), each `t` thick across the surface (vertical: across x).
struct Panel {
    glm::vec2 root, tip;          // (x, y) of root and tip
    glm::vec2 rootZ, tipZ;        // (front, back)
    float rootT, tipT;
    bool vertical = false;
};
void panel(Out& out, const Panel& p, const Surface& s, bool mirrored = true) {
    for (const float side : mirrored ? std::initializer_list<float>{1.0f, -1.0f} : std::initializer_list<float>{1.0f}) {
        const auto at = [&](glm::vec2 xy, float z, float t, float d) {
            return p.vertical ? glm::vec3(xy.x + d * t * 0.5f, xy.y, z) : glm::vec3(side * xy.x, xy.y + d * t * 0.5f, z);
        };
        hexa(out, {at(p.root, p.rootZ.x, p.rootT, -1), at(p.root, p.rootZ.y, p.rootT, -1), at(p.tip, p.tipZ.y, p.tipT, -1),
                   at(p.tip, p.tipZ.x, p.tipT, -1), at(p.root, p.rootZ.x, p.rootT, 1), at(p.root, p.rootZ.y, p.rootT, 1),
                   at(p.tip, p.tipZ.y, p.tipT, 1), at(p.tip, p.tipZ.x, p.tipT, 1)},
             s);
    }
}

// A square rod from a to b, w thick.
void rod(Out& out, glm::vec3 a, glm::vec3 b, float w, const Surface& s) {
    const glm::vec3 d = glm::normalize(b - a);
    const glm::vec3 u = glm::normalize(glm::cross(d, std::abs(d.z) < 0.9f ? glm::vec3(0, 0, 1) : glm::vec3(1, 0, 0))) * w;
    const glm::vec3 v = glm::normalize(glm::cross(d, u)) * w;
    hexa(out, {a - u - v, a + u - v, a + u + v, a - u + v, b - u - v, b + u - v, b + u + v, b - u + v}, s);
}

// A smooth tube along z through elliptic sections, capped at both ends.
struct Ring {
    float z, cy, rx, ry, cx = 0.0f;
};
void tube(Out& out, const std::vector<Ring>& rings, const Surface& s, int seg = 14) {
    const auto point = [&](const Ring& r, int i) {
        const float a = kTwoPi * float(i) / float(seg);
        return glm::vec3(r.cx + r.rx * std::cos(a), r.cy + r.ry * std::sin(a), r.z);
    };
    const auto normal = [&](std::size_t k, int i) {
        const Ring& r = rings[k];
        const float a = kTwoPi * float(i) / float(seg);
        const Ring& f = rings[k + 1 < rings.size() ? k + 1 : k];
        const Ring& b = rings[k > 0 ? k - 1 : k];
        const float dz = f.z - b.z, dr = (f.rx + f.ry) - (b.rx + b.ry);
        const float slope = std::abs(dz) > 1e-4f ? -0.5f * dr / dz : 0.0f;
        return glm::normalize(glm::vec3(std::cos(a) / r.rx, std::sin(a) / r.ry, slope / std::max(r.rx, r.ry)));
    };
    for (std::size_t k = 0; k + 1 < rings.size(); ++k)
        for (int i = 0; i < seg; ++i) {
            const glm::vec3 p[4] = {point(rings[k], i), point(rings[k], i + 1), point(rings[k + 1], i + 1), point(rings[k + 1], i)};
            const glm::vec3 n[4] = {normal(k, i), normal(k, i + 1), normal(k + 1, i + 1), normal(k + 1, i)};
            const glm::vec3 axis(rings[k].cx, rings[k].cy, (rings[k].z + rings[k + 1].z) * 0.5f);
            const bool out_ = glm::dot(glm::cross(p[1] - p[0], p[2] - p[0]), (p[0] + p[2]) * 0.5f - axis) > 0.0f;
            for (const int j : out_ ? std::initializer_list<int>{0, 1, 2, 0, 2, 3} : std::initializer_list<int>{0, 2, 1, 0, 3, 2})
                push(out, p[j], n[j], s);
        }
    for (const std::size_t k : {std::size_t(0), rings.size() - 1}) {
        const Ring& r = rings[k];
        const glm::vec3 c(r.cx, r.cy, r.z), inside = c - glm::vec3(0, 0, k == 0 ? -1.0f : 1.0f);
        for (int i = 0; i < seg; ++i) tri(out, c, point(r, i), point(r, i + 1), inside, s);
    }
}

// A wheel of radius r and half width w on the axle through c (along x).
void wheel(Out& out, glm::vec3 c, float r, float w) {
    const std::size_t first = out.size();
    tube(out, {{-w, 0.0f, r, r}, {w, 0.0f, r, r}}, kDark, 10);
    for (std::size_t i = first; i < out.size(); ++i) {  // axis z -> x (a proper turn)
        const glm::vec3 p = out[i].pos, n = out[i].normal;
        out[i].pos = c + glm::vec3(p.z, p.y, -p.x);
        out[i].normal = {n.z, n.y, -n.x};
    }
}

}  // namespace

CraftSpec craftSpec(Craft c) {
    CraftSpec s;
    switch (c) {
        case Craft::Jet:
            s.mass = 7000.0f, s.vMax = 250.0f, s.vTakeoff = 69.0f, s.accel = 8.0f;
            s.rollRate = 1.6f, s.pitchRate = 0.7f, s.yawRate = 0.4f;
            s.nose = {0.0f, 0.0f, 5.0f}, s.mainL = {1.35f, 0.0f, -0.8f}, s.strut = 0.6f, s.wheelR = 0.35f;
            s.hullCentre = {0.0f, 1.75f, 0.0f}, s.hullHalf = {0.85f, 0.9f, 7.4f};
            s.wingCentre = {0.0f, 1.05f, -1.2f}, s.wingHalf = {6.7f, 0.15f, 1.6f};
            s.door = {2.2f, 0.0f, 3.8f};
            s.probes = {{0, 1.4f, 7.6f}, {0, 1.6f, -7.4f}, {6.7f, 1.25f, -2.3f}, {-6.7f, 1.25f, -2.3f}, {0, 0.83f, 0}, {0, 0.9f, -3.0f}};
            return s;
        case Craft::Fighter:
            s.mass = 12000.0f, s.vMax = 850.0f, s.vTakeoff = 75.0f, s.accel = 22.0f;
            s.rollRate = 4.0f, s.pitchRate = 1.4f, s.yawRate = 0.6f;
            s.nose = {0.0f, 0.0f, 4.5f}, s.mainL = {1.25f, 0.0f, -1.0f}, s.strut = 0.8f, s.wheelR = 0.38f;
            s.hullCentre = {0.0f, 1.95f, 0.0f}, s.hullHalf = {0.9f, 0.8f, 7.4f};
            s.wingCentre = {0.0f, 1.85f, -1.5f}, s.wingHalf = {4.75f, 0.12f, 3.0f};
            s.door = {2.0f, 0.0f, 3.5f};
            s.probes = {{0, 1.9f, 7.6f}, {0, 1.4f, -7.4f}, {4.75f, 1.8f, -3.3f}, {-4.75f, 1.8f, -3.3f}, {0, 1.0f, 1.5f}, {2.8f, 1.85f, -6.8f}, {-2.8f, 1.85f, -6.8f}};
            return s;
        case Craft::Heli:  // vTakeoff: the speed its controls are fully effective at
            s.mass = 2200.0f, s.vMax = 67.0f, s.vTakeoff = 20.0f, s.accel = 0.0f;
            s.rollRate = 1.5f, s.pitchRate = 1.2f, s.yawRate = 1.3f;
            s.nose = {0.0f, 0.0f, 1.5f}, s.mainL = {1.0f, 0.0f, -0.9f}, s.strut = 0.25f, s.wheelR = 0.05f;
            s.hullCentre = {0.0f, 1.4f, 0.2f}, s.hullHalf = {0.8f, 0.85f, 2.3f};
            s.wingCentre = {0.0f, 1.65f, -4.6f}, s.wingHalf = {0.25f, 0.3f, 2.3f};
            s.prop = {0.0f, 2.7f, 0.2f};
            s.door = {1.9f, 0.0f, 0.8f};
            s.probes = {{0, 1.0f, 2.6f}, {0, 1.75f, -7.0f}, {0.85f, 1.4f, 0.2f}, {-0.85f, 1.4f, 0.2f}, {0, 0.5f, 0.2f}};
            return s;
        default:  // Cessna
            s.nose = {0.0f, 0.0f, 2.5f}, s.mainL = {1.2f, 0.0f, -0.25f}, s.strut = 0.5f, s.wheelR = 0.28f;
            s.hullCentre = {0.0f, 1.45f, -0.5f}, s.hullHalf = {0.55f, 0.6f, 4.0f};
            s.wingCentre = {0.0f, 2.2f, 0.05f}, s.wingHalf = {5.5f, 0.08f, 0.8f};
            s.prop = {0.0f, 1.25f, 3.5f};
            s.door = {1.7f, 0.0f, 0.6f};
            s.probes = {{0, 0.3f, 3.5f}, {0, 1.2f, -4.6f}, {5.5f, 2.2f, 0}, {-5.5f, 2.2f, 0}, {0, 0.8f, 1.6f}, {0, 0.95f, -2.0f}};
            return s;
    }
}

std::vector<Vertex> craftBody(Craft c) {
    Out out;
    switch (c) {
        case Craft::Jet:
            tube(out, {{-7.4f, 2.0f, 0.12f, 0.15f}, {-4.8f, 1.85f, 0.6f, 0.65f}, {-2.5f, 1.75f, 0.85f, 0.92f}, {4.5f, 1.75f, 0.85f, 0.92f},
                       {6.0f, 1.7f, 0.75f, 0.8f}, {7.1f, 1.6f, 0.45f, 0.42f}, {7.6f, 1.55f, 0.08f, 0.08f}}, kWhite, 16);
            hexa(out, {glm::vec3(0.66f, 2.0f, 6.3f), {0.66f, 2.0f, 5.2f}, {-0.66f, 2.0f, 5.2f}, {-0.66f, 2.0f, 6.3f},
                       {0.5f, 2.5f, 5.55f}, {0.5f, 2.5f, 5.15f}, {-0.5f, 2.5f, 5.15f}, {-0.5f, 2.5f, 5.55f}}, kGlass);
            for (int i = 0; i < 7; ++i)
                for (const float x : {0.83f, -0.83f}) {
                    const float z = 4.0f - 0.95f * float(i);
                    hexa(out, {glm::vec3(x - 0.04f, 1.8f, z + 0.22f), {x - 0.04f, 1.8f, z - 0.22f}, {x + 0.04f, 1.8f, z - 0.22f}, {x + 0.04f, 1.8f, z + 0.22f},
                               {x - 0.04f, 2.12f, z + 0.22f}, {x - 0.04f, 2.12f, z - 0.22f}, {x + 0.04f, 2.12f, z - 0.22f}, {x + 0.04f, 2.12f, z + 0.22f}}, kGlass);
                }
            panel(out, {{0.0f, 0.95f}, {6.7f, 1.25f}, {1.6f, -2.4f}, {-1.3f, -2.5f}, 0.3f, 0.12f}, kWhite);
            for (const float x : {1.45f, -1.45f}) {
                tube(out, {{-6.2f, 2.15f, 0.33f, 0.33f, x}, {-5.6f, 2.15f, 0.45f, 0.45f, x}, {-3.6f, 2.15f, 0.48f, 0.48f, x}, {-3.4f, 2.15f, 0.3f, 0.3f, x}}, kMetal, 12);
                hexa(out, {glm::vec3(x * 0.45f, 2.0f, -4.0f), {x * 0.45f, 2.0f, -5.3f}, {x * 0.8f, 2.0f, -5.3f}, {x * 0.8f, 2.0f, -4.0f},
                           {x * 0.45f, 2.3f, -4.0f}, {x * 0.45f, 2.3f, -5.3f}, {x * 0.8f, 2.3f, -5.3f}, {x * 0.8f, 2.3f, -4.0f}}, kWhite);
            }
            panel(out, {{0.0f, 2.4f}, {0.0f, 4.4f}, {-4.9f, -7.3f}, {-6.6f, -7.7f}, 0.2f, 0.14f, true}, kNavy, false);
            panel(out, {{0.0f, 4.35f}, {2.6f, 4.35f}, {-6.5f, -7.7f}, {-7.2f, -7.9f}, 0.12f, 0.08f}, kNavy);
            break;
        case Craft::Fighter:
            tube(out, {{-7.4f, 1.95f, 0.55f, 0.55f}, {-6.5f, 1.95f, 0.65f, 0.62f}, {-4.5f, 1.95f, 0.85f, 0.75f}, {2.5f, 1.95f, 0.85f, 0.75f},
                       {4.8f, 2.0f, 0.55f, 0.6f}, {6.5f, 1.95f, 0.35f, 0.35f}, {7.6f, 1.95f, 0.06f, 0.06f}}, kGrey, 16);
            tube(out, {{-7.9f, 1.95f, 0.5f, 0.5f}, {-7.3f, 1.95f, 0.56f, 0.56f}}, kMetal, 14);
            hexa(out, {glm::vec3(0.45f, 2.4f, 5.4f), {0.45f, 2.4f, 2.4f}, {-0.45f, 2.4f, 2.4f}, {-0.45f, 2.4f, 5.4f},
                       {0.3f, 2.95f, 4.4f}, {0.3f, 2.95f, 3.0f}, {-0.3f, 2.95f, 3.0f}, {-0.3f, 2.95f, 4.4f}}, kGlass);
            hexa(out, {glm::vec3(0.5f, 1.0f, 3.2f), {0.5f, 1.0f, 0.5f}, {-0.5f, 1.0f, 0.5f}, {-0.5f, 1.0f, 3.2f},
                       {0.5f, 1.45f, 3.2f}, {0.5f, 1.45f, 0.5f}, {-0.5f, 1.45f, 0.5f}, {-0.5f, 1.45f, 3.2f}}, kDark);
            panel(out, {{0.0f, 1.85f}, {4.75f, 1.8f}, {2.6f, -4.6f}, {-2.6f, -3.9f}, 0.25f, 0.08f}, kGrey);
            panel(out, {{0.0f, 2.6f}, {0.0f, 4.8f}, {-2.8f, -6.6f}, {-5.4f, -7.0f}, 0.2f, 0.12f, true}, kGrey, false);
            panel(out, {{0.0f, 1.85f}, {2.8f, 1.85f}, {-5.0f, -7.3f}, {-6.2f, -7.4f}, 0.1f, 0.06f}, kGrey);
            break;
        case Craft::Heli: {
            const Surface blue{Material::TrimPaint, {0.12f, 0.3f, 0.62f}};
            tube(out, {{-2.3f, 1.55f, 0.3f, 0.35f}, {-1.6f, 1.45f, 0.7f, 0.75f}, {-0.5f, 1.4f, 0.82f, 0.88f}, {1.0f, 1.35f, 0.8f, 0.85f},
                       {1.9f, 1.2f, 0.68f, 0.7f}, {2.5f, 1.05f, 0.4f, 0.42f}, {2.75f, 1.0f, 0.08f, 0.1f}}, kWhite, 16);
            hexa(out, {glm::vec3(0.72f, 0.75f, 2.45f), {0.84f, 1.2f, 1.6f}, {-0.84f, 1.2f, 1.6f}, {-0.72f, 0.75f, 2.45f},
                       {0.62f, 1.55f, 2.35f}, {0.7f, 2.05f, 1.2f}, {-0.7f, 2.05f, 1.2f}, {-0.62f, 1.55f, 2.35f}}, kGlass);
            for (const float x : {0.86f, -0.86f})  // side windows and a blue stripe
                hexa(out, {glm::vec3(x - 0.05f, 1.45f, 1.2f), {x - 0.05f, 1.45f, -0.6f}, {x + 0.05f, 1.45f, -0.6f}, {x + 0.05f, 1.45f, 1.2f},
                           {x * 0.95f - 0.05f, 2.0f, 1.0f}, {x * 0.95f - 0.05f, 2.0f, -0.5f}, {x * 0.95f + 0.05f, 2.0f, -0.5f}, {x * 0.95f + 0.05f, 2.0f, 1.0f}}, kGlass);
            tube(out, {{-1.6f, 1.05f, 0.72f, 0.12f}, {1.3f, 1.05f, 0.72f, 0.12f}}, blue, 12);
            tube(out, {{-7.0f, 1.75f, 0.1f, 0.12f}, {-4.0f, 1.65f, 0.18f, 0.2f}, {-2.2f, 1.6f, 0.3f, 0.3f}}, blue, 12);
            hexa(out, {glm::vec3(0.5f, 2.0f, 0.9f), {0.5f, 2.0f, -1.4f}, {-0.5f, 2.0f, -1.4f}, {-0.5f, 2.0f, 0.9f},
                       {0.4f, 2.45f, 0.6f}, {0.4f, 2.45f, -1.2f}, {-0.4f, 2.45f, -1.2f}, {-0.4f, 2.45f, 0.6f}}, kWhite);  // the engine cowl
            rod(out, {0.0f, 2.4f, 0.2f}, {0.0f, 2.62f, 0.2f}, 0.08f, kMetal);  // the mast
            panel(out, {{0.0f, 1.7f}, {0.0f, 2.7f}, {-6.3f, -7.1f}, {-6.8f, -7.25f}, 0.1f, 0.06f, true}, blue, false);
            panel(out, {{0.0f, 1.7f}, {1.0f, 1.7f}, {-5.6f, -6.2f}, {-5.7f, -6.1f}, 0.06f, 0.05f}, blue);
            for (const float a : {0.0f, 1.5708f}) {  // the tail rotor, still (too fast to see)
                const glm::vec3 c(-0.14f, 2.3f, -6.9f), d(0.0f, 0.65f * std::cos(a), 0.65f * std::sin(a));
                rod(out, c - d, c + d, 0.035f, kDark);
            }
            break;
        }
        default:  // Cessna
            tube(out, {{-4.6f, 1.65f, 0.08f, 0.1f}, {-2.5f, 1.48f, 0.3f, 0.36f}, {-1.0f, 1.42f, 0.48f, 0.55f}, {0.2f, 1.45f, 0.6f, 0.65f},
                       {1.6f, 1.45f, 0.6f, 0.65f}, {2.6f, 1.3f, 0.55f, 0.55f}, {3.3f, 1.25f, 0.42f, 0.4f}}, kWhite, 14);
            hexa(out, {glm::vec3(0.58f, 1.7f, 1.5f), {0.58f, 1.7f, -0.6f}, {-0.58f, 1.7f, -0.6f}, {-0.58f, 1.7f, 1.5f},
                       {0.52f, 2.16f, 0.85f}, {0.52f, 2.16f, -0.35f}, {-0.52f, 2.16f, -0.35f}, {-0.52f, 2.16f, 0.85f}}, kGlass);
            panel(out, {{0.0f, 2.2f}, {5.5f, 2.25f}, {0.85f, -0.75f}, {0.75f, -0.55f}, 0.16f, 0.1f}, kWhite);
            panel(out, {{5.0f, 2.22f}, {5.5f, 2.25f}, {0.8f, -0.68f}, {0.75f, -0.55f}, 0.18f, 0.12f}, kRed);  // wing tips
            for (const float x : {1.0f, -1.0f}) rod(out, {x * 0.5f, 1.0f, 0.1f}, {x * 2.7f, 2.12f, 0.1f}, 0.04f, kWhite);
            panel(out, {{0.0f, 1.6f}, {1.7f, 1.6f}, {-3.6f, -4.6f}, {-3.8f, -4.5f}, 0.08f, 0.06f}, kWhite);
            panel(out, {{0.0f, 1.75f}, {0.0f, 2.85f}, {-3.3f, -4.65f}, {-4.1f, -4.75f}, 0.1f, 0.08f, true}, kRed, false);
            break;
    }
    return out;
}

std::vector<Vertex> craftProp(Craft c) {
    Out out;
    if (c == Craft::Heli) {  // the main rotor: a hub and two long blades, turned about y
        const glm::vec3 hub = craftSpec(c).prop;
        tube(out, {{hub.z - 0.25f, hub.y, 0.25f, 0.1f}, {hub.z + 0.25f, hub.y, 0.25f, 0.1f}}, kMetal, 10);
        for (const float s : {1.0f, -1.0f})
            hexa(out, {hub + glm::vec3(s * 0.2f, -0.02f, -0.15f), hub + glm::vec3(s * 5.0f, -0.02f, -0.12f), hub + glm::vec3(s * 5.0f, -0.02f, 0.12f),
                       hub + glm::vec3(s * 0.2f, -0.02f, 0.15f), hub + glm::vec3(s * 0.2f, 0.03f, -0.15f), hub + glm::vec3(s * 5.0f, 0.02f, -0.12f),
                       hub + glm::vec3(s * 5.0f, 0.02f, 0.12f), hub + glm::vec3(s * 0.2f, 0.03f, 0.15f)},
                 Surface{Material::Aluminum, {0.12f, 0.12f, 0.13f}});
        return out;
    }
    if (c != Craft::Cessna) return out;
    const glm::vec3 hub = craftSpec(c).prop;
    tube(out, {{hub.z - 0.15f, hub.y, 0.2f, 0.2f}, {hub.z + 0.1f, hub.y, 0.16f, 0.16f}, {hub.z + 0.3f, hub.y, 0.04f, 0.04f}}, kRed, 10);
    for (const float s : {1.0f, -1.0f})
        hexa(out, {hub + glm::vec3(0.0f, s * 0.1f, -0.03f), hub + glm::vec3(0.0f, s * 0.95f, -0.02f), hub + glm::vec3(0.08f * s, s * 0.95f, -0.02f),
                   hub + glm::vec3(0.1f * s, s * 0.1f, -0.03f), hub + glm::vec3(0.0f, s * 0.1f, 0.03f), hub + glm::vec3(0.0f, s * 0.95f, 0.02f),
                   hub + glm::vec3(0.08f * s, s * 0.95f, 0.02f), hub + glm::vec3(0.1f * s, s * 0.1f, 0.03f)},
             Surface{Material::Aluminum, {0.15f, 0.15f, 0.15f}});
    return out;
}

std::vector<Vertex> craftGear(Craft c) {
    Out out;
    const CraftSpec s = craftSpec(c);
    if (c == Craft::Heli) {  // two skids on bent cross tubes
        for (const float side : {1.0f, -1.0f}) {
            const float x = side * s.mainL.x;
            rod(out, {x, 0.05f, -1.4f}, {x, 0.05f, 1.6f}, 0.05f, kMetal);
            rod(out, {x, 0.05f, 1.6f}, {x, 0.3f, 2.0f}, 0.05f, kMetal);
            for (const float z : {1.0f, -0.9f}) rod(out, {x, 0.05f, z}, {side * 0.55f, 0.85f, z}, 0.04f, kMetal);
        }
        return out;
    }
    const float top = c == Craft::Cessna ? 0.85f : c == Craft::Jet ? 0.9f : 1.15f;
    const float noseR = s.wheelR * 0.8f;
    rod(out, {0.0f, top, s.nose.z}, {0.0f, noseR, s.nose.z}, 0.05f, kMetal);
    wheel(out, {0.0f, noseR, s.nose.z}, noseR, 0.08f);
    for (const float side : {1.0f, -1.0f}) {
        const glm::vec3 w(side * s.mainL.x, s.wheelR, s.mainL.z);
        rod(out, {side * 0.5f, top, s.mainL.z}, w, 0.05f, kMetal);
        wheel(out, w, s.wheelR, 0.1f);
    }
    return out;
}

}  // namespace gen
