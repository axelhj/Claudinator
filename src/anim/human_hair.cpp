#include "anim/human_hair.hpp"

#include "rng.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace anim {

namespace {

constexpr float kPi = std::numbers::pi_v<float>;

struct Style {
    int roots = 0;
    float length = 0.0f, width = 0.0f;  // m at 1.8 m
    float gravity = 0.0f;               // how fast a strand turns down off the scalp
    float lift = 0.0f;                  // m off the scalp at the root (more toward the tip)
    int steps = 0;
    bool falls = false, parted = false, tied = false;
};

Style styleOf(Hair h) {
    switch (h) {
        case Hair::Short: return {650, 0.065f, 0.011f, 0.04f, 0.006f, 6, false, false, false};
        case Hair::Bob: return {750, 0.2f, 0.013f, 0.55f, 0.005f, 10, true, true, false};
        case Hair::Long: return {800, 0.37f, 0.015f, 0.65f, 0.005f, 12, true, true, false};
        case Hair::Ponytail:
        case Hair::Bun: return {700, 0.16f, 0.011f, 0.08f, 0.003f, 9, false, false, true};
        default: return {};
    }
}

}  // namespace

void hairStrands(SkinBuilder& b, const Look& look, const Scalp& sc) {
    const Style st = styleOf(look.hair);
    if (st.roots == 0) return;
    const float s = sc.scale;
    const glm::vec3 c = sc.centre;
    Rng r(rng::hash(std::uint32_t(look.hairColor.r * 9973.0f), std::uint32_t(look.skin.g * 7919.0f), int(look.hair),
                    std::uint32_t(look.build.height * 1000.0f)));
    // Onto the scalp at `lift` (hug), or only out of the head where a point sinks into it.
    const auto outside = [&](glm::vec3 p, float lift, bool hug) {
        const glm::vec3 d = (p - c) / sc.radii;
        const float len = glm::length(d);
        if (len < 1e-5f) return p;
        const float th = std::atan2(d.x, -d.z), ph = std::asin(std::clamp(d.y / len, -1.0f, 1.0f));
        const glm::vec3 q = sc.at(th, ph, lift);
        return hug || glm::dot(p - c, p - c) < glm::dot(q - c, q - c) ? q : p;
    };
    std::vector<glm::vec3> pts;
    for (int tries = 0, placed = 0; placed < st.roots && tries < st.roots * 4; ++tries) {
        const float th = r.uniform(-kPi, kPi), lo = sc.hairline(th);
        const float ph = std::asin(glm::mix(std::sin(lo), 1.0f, r.uniform(0.0f, 1.0f)));
        if (ph > sc.hatLine - 0.03f) continue;
        ++placed;
        float lift = st.lift * r.uniform(0.3f, 1.8f) * s;  // layered: some lie low, some on top
        const float grow = st.lift * r.uniform(1.0f, 2.5f) * s / float(st.steps);
        glm::vec3 p = sc.at(th, ph, lift);
        const glm::vec3 down = glm::normalize(sc.at(th, ph - 0.05f, lift) - p);
        const glm::vec3 around = glm::normalize(sc.at(th + 0.05f, ph, lift) - p);
        const glm::vec3 n = glm::normalize(p - c);
        const float front = std::max(0.0f, std::cos(th));
        glm::vec3 v = down;
        if (st.tied) {
            v = sc.tie - p;
            v = glm::normalize(v - n * glm::dot(v, n) + down * 0.05f);
        } else if (st.parted) {  // away from the parting, so the face stays clear
            v = glm::normalize(down + around * ((th >= 0.0f ? 1.0f : -1.0f) * 1.1f * front));
        } else {  // short: the front swept back over the top, the sides and back combed down
            const float back = glm::smoothstep(0.35f, 0.85f, front) * glm::smoothstep(sc.hairline(th), sc.hairline(th) + 0.5f, ph + 0.25f);
            v = glm::normalize(down * (1.0f - 1.9f * back) + around * r.uniform(-0.2f, 0.2f));
        }
        v = glm::normalize(v + glm::vec3(r.uniform(-0.12f, 0.12f), r.uniform(-0.12f, 0.12f), r.uniform(-0.12f, 0.12f)));
        const float step = st.length * s / float(st.steps) * r.uniform(0.8f, 1.15f);
        pts.assign(1, p);
        for (int k = 1; k <= st.steps; ++k) {
            v = glm::normalize(v + glm::vec3(0.0f, -st.gravity, 0.0f));
            if (st.tied) v = glm::normalize(glm::mix(v, glm::normalize(sc.tie - p), 0.4f));
            p += v * step;
            lift += grow;
            // Short and tied hair lies on the head; falling hair hugs it down to the ears.
            p = outside(p, lift, !st.falls || p.y > c.y - 0.1f * sc.radii.y);
            if (st.falls) {
                // Clear of the face, and down the back of the neck and over the shoulders.
                const glm::vec3 e = (p - c) / sc.radii;
                if (e.z < -0.35f && e.y < 0.45f && std::abs(e.x) < 0.8f)
                    p.x = c.x + (e.x >= 0.0f ? 1.0f : -1.0f) * 0.8f * sc.radii.x;
                if (p.y < c.y) {
                    const glm::vec2 h(p.x - c.x, p.z - c.z - 0.01f * s);
                    const float most = sc.radii.x + 0.015f * s, len = glm::length(h);
                    if (len < most && len > 1e-5f) p = glm::vec3(c.x + h.x / len * most, p.y, c.z + 0.01f * s + h.y / len * most);
                }
            }
            pts.push_back(p);
            if (st.tied && glm::length(p - sc.tie) < 0.012f * s) break;
        }
        // The ribbon: tapered, lying along the scalp (its normal outward), both faces.
        const float width = st.width * s * r.uniform(0.75f, 1.25f), tone = r.uniform(0.75f, 1.2f);
        const std::size_t m = pts.size();
        if (m < 2) continue;
        std::vector<SkinVertex> left(m), right(m);
        float along = 0.0f;
        for (std::size_t k = 0; k < m; ++k) {
            const glm::vec3 dir = glm::normalize(pts[std::min(k + 1, m - 1)] - pts[k > 0 ? k - 1 : 0]);
            glm::vec3 out = glm::normalize(pts[k] - c);
            out = glm::normalize(out - dir * glm::dot(out, dir) + glm::vec3(1e-4f, 0.0f, 0.0f));
            const glm::vec3 across = glm::normalize(glm::cross(dir, out));
            const float t = float(k) / float(m - 1), w = width * (1.0f - 0.75f * t) * 0.5f;
            if (k > 0) along += glm::length(pts[k] - pts[k - 1]);
            const Bind bb = pts[k].y > c.y - 0.06f * s ? sc.bindAt(pts[k])
                                                        : bind(bone::Head, bone::Chest, 0.7f * std::clamp((c.y - 0.05f * s - pts[k].y) / (0.1f * s), 0.0f, 1.0f));
            SkinVertex vtx;
            vtx.normal = out;
            vtx.color = look.hairColor * tone * (0.8f + 0.3f * t);
            vtx.material = Material::Cloth;
            vtx.windowId = kHairStrand;
            vtx.joints = bb.joints, vtx.weights = bb.weights;
            left[k] = right[k] = vtx;
            left[k].pos = pts[k] - across * w, right[k].pos = pts[k] + across * w;
            left[k].uv = {0.0f, along}, right[k].uv = {1.0f, along};
        }
        for (int side = 0; side < 2; ++side)
            for (std::size_t k = 1; k < m; ++k) {
                SkinVertex a = left[k - 1], bb = right[k - 1], cc = right[k], d = left[k];
                if (side == 1) a.normal = -a.normal, bb.normal = -bb.normal, cc.normal = -cc.normal, d.normal = -d.normal;
                b.tri(a, bb, cc);
                b.tri(a, cc, d);
            }
    }
}

}  // namespace anim
