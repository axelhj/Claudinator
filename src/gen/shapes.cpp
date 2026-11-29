#include "gen/shapes.hpp"

#include <cmath>
#include <numbers>

namespace gen {

namespace {
constexpr float kTwoPi = 2.0f * std::numbers::pi_v<float>;
const Surface kTyre{Material::Rubber, {0.12f, 0.12f, 0.12f}};
}  // namespace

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
void panel(Out& out, const Panel& p, const Surface& s, bool mirrored) {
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
void tube(Out& out, const std::vector<Ring>& rings, const Surface& s, int seg) {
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
    tube(out, {{-w, 0.0f, r, r}, {w, 0.0f, r, r}}, kTyre, 10);
    for (std::size_t i = first; i < out.size(); ++i) {  // axis z -> x (a proper turn)
        const glm::vec3 p = out[i].pos, n = out[i].normal;
        out[i].pos = c + glm::vec3(p.z, p.y, -p.x);
        out[i].normal = {n.z, n.y, -n.x};
    }
}

}  // namespace gen
