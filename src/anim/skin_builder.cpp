#include "anim/skin_builder.hpp"

#include <cmath>
#include <numbers>

namespace anim {

namespace {

constexpr float kTau = 2.0f * std::numbers::pi_v<float>;

float signedPow(float x, float e) { return std::copysign(std::pow(std::abs(x), e), x); }

SkinVertex vertex(glm::vec3 p, glm::vec3 n, glm::vec2 uv, const Paint& paint, const Bind& b) {
    SkinVertex v;
    v.pos = p;
    v.normal = n;
    v.uv = uv;
    v.color = paint.color;
    v.material = paint.material;
    v.joints = b.joints;
    v.weights = b.weights;
    return v;
}

}  // namespace

void SkinBuilder::tri(const SkinVertex& a, const SkinVertex& b, const SkinVertex& c) {
    const glm::vec3 fn = glm::cross(b.pos - a.pos, c.pos - a.pos);
    if (glm::dot(fn, fn) < 1e-14f) return;
    out_.push_back(a);
    if (glm::dot(fn, a.normal + b.normal + c.normal) >= 0.0f) {
        out_.push_back(b);
        out_.push_back(c);
    } else {
        out_.push_back(c);
        out_.push_back(b);
    }
}

void SkinBuilder::tube(const std::vector<Station>& st, glm::vec3 A, glm::vec3 B, int around, const PaintAt& paint,
                       bool capStart, bool capEnd, float square) {
    const std::size_t n = st.size();
    if (n < 2) return;
    const float e = 2.0f / square;
    std::vector<std::vector<SkinVertex>> rings(n);
    std::vector<glm::vec3> axes(n);
    float along = 0.0f;
    for (std::size_t i = 0; i < n; ++i) {
        const Station& lo = st[i > 0 ? i - 1 : 0];
        const Station& hi = st[i + 1 < n ? i + 1 : n - 1];
        glm::vec3 axis = hi.c - lo.c;
        const float len = glm::length(axis);
        axis = len > 1e-6f ? axis / len : glm::normalize(glm::cross(A, B));
        axes[i] = axis;
        const float slope = len > 1e-6f ? (0.5f * (hi.a + hi.b) - 0.5f * (lo.a + lo.b)) / len : 0.0f;
        if (i > 0) along += glm::length(st[i].c - st[i - 1].c);
        const Station& s = st[i];
        for (int k = 0; k <= around; ++k) {
            const float t = kTau * float(k) / float(around);
            const float ct = std::cos(t), sn = std::sin(t);
            const glm::vec3 p = s.c + A * (s.a * signedPow(ct, e)) + B * (s.b * signedPow(sn, e));
            glm::vec3 nr = A * (ct / std::max(s.a, 1e-4f)) + B * (sn / std::max(s.b, 1e-4f));
            nr = glm::normalize(glm::normalize(nr) - axis * slope);
            rings[i].push_back(vertex(p, nr, {t * 0.5f * (s.a + s.b), along}, {}, s.bind));
        }
    }
    const auto painted = [&](SkinVertex v, const Paint& p) {
        v.color = p.color;
        v.material = p.material;
        return v;
    };
    for (std::size_t i = 0; i + 1 < n; ++i)
        for (int k = 0; k < around; ++k) {
            const SkinVertex &a = rings[i][std::size_t(k)], &b = rings[i][std::size_t(k + 1)];
            const SkinVertex &c = rings[i + 1][std::size_t(k + 1)], &d = rings[i + 1][std::size_t(k)];
            const Paint p = paint(0.25f * (a.pos + b.pos + c.pos + d.pos), kTau * (float(k) + 0.5f) / float(around));
            tri(painted(a, p), painted(b, p), painted(c, p));
            tri(painted(a, p), painted(c, p), painted(d, p));
        }
    const auto cap = [&](std::size_t i, float sign) {
        const glm::vec3 nr = axes[i] * sign;
        for (int k = 0; k < around; ++k) {
            const Paint p = paint(st[i].c, kTau * (float(k) + 0.5f) / float(around));
            SkinVertex c = vertex(st[i].c, nr, rings[i][0].uv, p, st[i].bind);
            SkinVertex a = painted(rings[i][std::size_t(k)], p), b = painted(rings[i][std::size_t(k + 1)], p);
            a.normal = b.normal = nr;
            tri(c, a, b);
        }
    };
    if (capStart) cap(0, -1.0f);
    if (capEnd) cap(n - 1, 1.0f);
}

void SkinBuilder::surface(const std::function<glm::vec3(float, float)>& pos, int nu, int nv, glm::vec3 inside,
                          const Paint& paint, const std::function<Bind(glm::vec3)>& bindAt, bool twoSided) {
    std::vector<SkinVertex> grid;
    constexpr float kE = 1e-3f;
    for (int j = 0; j <= nv; ++j)
        for (int i = 0; i <= nu; ++i) {
            const float u = float(i) / float(nu), v = float(j) / float(nv);
            const glm::vec3 p = pos(u, v);
            glm::vec3 nr = glm::cross(pos(u + kE, v) - pos(u - kE, v), pos(u, v + kE) - pos(u, v - kE));
            if (glm::dot(nr, nr) < 1e-14f) nr = p - inside;
            nr = glm::normalize(nr);
            if (glm::dot(nr, p - inside) < 0.0f) nr = -nr;
            grid.push_back(vertex(p, nr, {p.x + p.z, p.y}, paint, bindAt(p)));
        }
    const auto at = [&](int i, int j) { return grid[std::size_t(j * (nu + 1) + i)]; };
    for (int j = 0; j < nv; ++j)
        for (int i = 0; i < nu; ++i) {
            const SkinVertex a = at(i, j), b = at(i + 1, j), c = at(i + 1, j + 1), d = at(i, j + 1);
            tri(a, b, c);
            tri(a, c, d);
            if (!twoSided) continue;
            SkinVertex fa = a, fb = b, fc = c, fd = d;
            for (SkinVertex* x : {&fa, &fb, &fc, &fd}) x->normal = -x->normal;
            tri(fa, fb, fc);
            tri(fa, fc, fd);
        }
}

void SkinBuilder::ellipsoid(glm::vec3 c, glm::vec3 r, int around, int rings, const Paint& paint, const Bind& b) {
    surface(
        [&](float u, float v) {
            const float t = kTau * u, f = std::numbers::pi_v<float> * (v - 0.5f);
            return c + r * glm::vec3(std::cos(f) * std::sin(t), std::sin(f), -std::cos(f) * std::cos(t));
        },
        around, rings, c, paint, [&](glm::vec3) { return b; });
}

void SkinBuilder::box(glm::vec3 c, glm::vec3 h, const glm::mat3& rot, const Paint& paint, const Bind& b) {
    for (int axis = 0; axis < 3; ++axis)
        for (float s : {-1.0f, 1.0f}) {
            glm::vec3 n(0.0f), u(0.0f), v(0.0f);
            n[axis] = s;
            u[(axis + 1) % 3] = h[(axis + 1) % 3];
            v[(axis + 2) % 3] = h[(axis + 2) % 3];
            const glm::vec3 m = c + rot * (n * h[axis]), wn = rot * n;
            const glm::vec3 ru = rot * u, rv = rot * v;
            const SkinVertex a = vertex(m - ru - rv, wn, {0, 0}, paint, b), bb = vertex(m + ru - rv, wn, {1, 0}, paint, b);
            const SkinVertex cc = vertex(m + ru + rv, wn, {1, 1}, paint, b), d = vertex(m - ru + rv, wn, {0, 1}, paint, b);
            tri(a, bb, cc);
            tri(a, cc, d);
        }
}

}  // namespace anim
