#include "anim/rig.hpp"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

namespace anim {

int Rig::clip(std::string_view name) const {
    for (std::size_t i = 0; i < clips.size(); ++i)
        if (clips[i].name == name) return int(i);
    return -1;
}

int Rig::node(std::string_view name) const {
    for (std::size_t i = 0; i < nodes.size(); ++i)
        if (nodes[i].name == name) return int(i);
    return -1;
}

Pose restPose(const Rig& rig) {
    Pose p(rig.nodes.size());
    for (std::size_t i = 0; i < p.size(); ++i) p[i] = rig.nodes[i].rest;
    return p;
}

void sample(const Clip& clip, float t, bool loop, Pose& pose) {
    if (clip.duration > 0.0f)
        t = loop ? t - clip.duration * std::floor(t / clip.duration) : std::clamp(t, 0.0f, clip.duration);
    for (const Channel& c : clip.channels) {
        if (c.times.empty() || std::size_t(c.node) >= pose.size()) continue;
        const auto it = std::upper_bound(c.times.begin(), c.times.end(), t);
        const std::size_t hi = std::min(std::size_t(it - c.times.begin()), c.times.size() - 1);
        const std::size_t lo = hi > 0 ? hi - 1 : 0;
        float f = 0.0f;
        if (hi != lo && !c.step) f = std::clamp((t - c.times[lo]) / (c.times[hi] - c.times[lo]), 0.0f, 1.0f);
        if (it == c.times.end()) f = 1.0f;  // past the last key
        const glm::vec4 a = c.values[lo], b = c.values[hi];
        Trs& x = pose[std::size_t(c.node)];
        if (c.path == Channel::Rotation)
            x.r = glm::slerp(glm::quat(a.w, a.x, a.y, a.z), glm::quat(b.w, b.x, b.y, b.z), f);
        else if (c.path == Channel::Translation)
            x.t = glm::mix(glm::vec3(a), glm::vec3(b), f);
        else
            x.s = glm::mix(glm::vec3(a), glm::vec3(b), f);
    }
}

namespace {

void mixTrs(Trs& a, const Trs& b, float w) {
    a.t = glm::mix(a.t, b.t, w);
    a.s = glm::mix(a.s, b.s, w);
    glm::quat r = b.r;
    if (glm::dot(a.r, r) < 0.0f) r = -r;
    a.r = glm::normalize(glm::slerp(a.r, r, w));
}

}  // namespace

void blend(Pose& a, const Pose& b, float w) {
    if (w <= 0.0f) return;
    for (std::size_t i = 0; i < a.size(); ++i) mixTrs(a[i], b[i], w);
}

void blend(Pose& a, const Pose& b, float w, const std::vector<float>& mask) {
    if (w <= 0.0f) return;
    for (std::size_t i = 0; i < a.size(); ++i)
        if (mask[i] > 0.0f) mixTrs(a[i], b[i], w * mask[i]);
}

std::vector<float> subtreeMask(const Rig& rig, int root) {
    std::vector<float> m(rig.nodes.size(), 0.0f);
    for (std::size_t i = 0; i < m.size(); ++i)
        for (int n = int(i); n >= 0; n = rig.nodes[std::size_t(n)].parent)
            if (n == root) {
                m[i] = 1.0f;
                break;
            }
    return m;
}

std::vector<glm::mat4> globals(const Rig& rig, const Pose& pose) {
    std::vector<glm::mat4> g(pose.size());
    // glTF lists parents before children only by convention, so resolve recursively.
    std::vector<char> done(pose.size(), 0);
    const auto solve = [&](auto&& self, std::size_t i) -> const glm::mat4& {
        if (done[i]) return g[i];
        const Trs& x = pose[i];
        const glm::mat4 local =
            glm::translate(glm::mat4(1.0f), x.t) * glm::mat4_cast(x.r) * glm::scale(glm::mat4(1.0f), x.s);
        const int p = rig.nodes[i].parent;
        g[i] = p >= 0 ? self(self, std::size_t(p)) * local : local;
        done[i] = 1;
        return g[i];
    };
    for (std::size_t i = 0; i < g.size(); ++i) solve(solve, i);
    return g;
}

void skinMatrices(const Rig& rig, const std::vector<glm::mat4>& global, const glm::mat4& model,
                  std::vector<glm::mat4>& out) {
    out.resize(rig.joints.size());
    const glm::mat4 m = model * rig.fit;
    for (std::size_t j = 0; j < rig.joints.size(); ++j)
        out[j] = m * global[std::size_t(rig.joints[j].node)] * rig.joints[j].inverseBind;
}

void fitRig(Rig& rig) {
    rig.fit = glm::mat4(1.0f);
    std::vector<glm::mat4> skin;
    skinMatrices(rig, globals(rig, restPose(rig)), glm::mat4(1.0f), skin);
    glm::vec3 lo(1e30f), hi(-1e30f);
    for (const SkinVertex& v : rig.vertices) {
        glm::mat4 m(0.0f);
        for (int k = 0; k < 4; ++k) m += v.weights[k] * skin[v.joints[k]];
        const glm::vec3 p(m * glm::vec4(v.pos, 1.0f));
        lo = glm::min(lo, p), hi = glm::max(hi, p);
    }
    if (hi.y <= lo.y) return;
    const float s = kHeight / (hi.y - lo.y);
    const glm::vec3 base((lo.x + hi.x) * 0.5f, lo.y, (lo.z + hi.z) * 0.5f);
    // glTF characters face +z; ours face -z (Camera's yaw 0), so turn half round.
    rig.fit = glm::rotate(glm::mat4(1.0f), glm::pi<float>(), glm::vec3(0, 1, 0)) *
              glm::scale(glm::mat4(1.0f), glm::vec3(s)) * glm::translate(glm::mat4(1.0f), -base);
}

}  // namespace anim
