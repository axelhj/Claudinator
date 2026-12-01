#include "gen/tree.hpp"

#include "gen/plant_parts.hpp"
#include "rng.hpp"

#include <algorithm>
#include <cmath>

namespace gen {

using namespace plant;

namespace {

constexpr float kPi = 3.14159265f;

glm::vec3 horizontal(float a) { return {std::cos(a), 0.0f, std::sin(a)}; }

// The far tree: a 4-sided trunk to `top` and a few of the crown's clusters, grown to fill in
// for the rest, as coarse intersecting blobs.
std::vector<Vertex> farTree(std::uint64_t seed, glm::vec3 top, float trunkR, std::vector<Cluster> clusters,
                            glm::vec3 crownC, const Brush& bark, const Leafy& leafy) {
    std::vector<Vertex> v;
    tube(v, {0, -0.4f, 0}, top, trunkR * 1.2f, trunkR * 0.8f, 4, bark);
    for (Cluster& c : clusters) c.radii *= 1.2f;
    addCrown(v, clusters, crownC, 1, seed, leafy);
    return v;
}

}  // namespace

std::vector<Vertex> broadleafTree(std::uint64_t seed, int lod) {
    Rng r(seed);
    const float height = r.uniform(8.0f, 12.0f);
    const float trunkTop = height * r.uniform(0.22f, 0.3f);
    const float trunkR = r.uniform(0.17f, 0.26f);
    const glm::vec3 lean(r.uniform(-0.35f, 0.35f), 0.0f, r.uniform(-0.35f, 0.35f));
    const float rx = height * r.uniform(0.36f, 0.46f);
    const glm::vec3 radii(rx, (height - trunkTop) * 0.5f, rx * r.uniform(0.85f, 1.0f));
    const glm::vec3 crownC = glm::vec3(0.0f, trunkTop + radii.y, 0.0f) + lean * 1.4f;
    const glm::vec3 top = glm::vec3(0.0f, trunkTop, 0.0f) + lean;

    // Leaf clusters: one filling the middle, the rest round the upper and outer crown.
    std::vector<Cluster> clusters{{crownC, glm::vec3(0.62f * std::min(radii.x, radii.y))}};
    const int n = r.range(9, 12);
    const float mean = (radii.x + radii.y + radii.z) / 3.0f;
    for (int k = 0; k < n; ++k) {
        glm::vec3 d = k == 0 ? glm::vec3(0, 1, 0) : randomDir(r);
        d.y = d.y * 0.8f + 0.2f;  // fewer underneath
        d = glm::normalize(d);
        clusters.push_back({crownC + d * radii * r.uniform(0.45f, 0.68f),
                            glm::vec3(mean * r.uniform(0.38f, 0.5f))});
    }

    const Brush bark{Material::Bark, glm::vec3(1.0f), 0};
    const Leafy leafy{kBroadleaf, glm::vec3(1.0f), 17, 1.05f, 0.55f, 0};
    if (lod > 0) return farTree(seed, top, trunkR, {clusters.begin(), clusters.begin() + 5}, crownC, bark, leafy);
    std::vector<Vertex> v;
    const int sides = 8;
    tube(v, {0, -0.4f, 0}, {0, 0.5f, 0}, trunkR * 1.4f, trunkR, sides, bark);
    tube(v, {0, 0.5f, 0}, top, trunkR, trunkR * 0.75f, sides, bark, 0.9f);
    const glm::vec3 leaderEnd = crownC + lean * 0.5f;
    tube(v, top, leaderEnd, trunkR * 0.75f, trunkR * 0.3f, sides - 2, bark);
    if (lod == 0) {
        knot(v, top, trunkR * 0.8f, bark);
        // Branches start on the leader's axis, thinner than the leader there, so their open
        // ends stay inside it.
        Rng b(rng::hash(seed, 3));
        for (std::size_t k = 1; k < clusters.size(); ++k) {
            const float t = b.uniform(0.0f, 0.6f);
            const glm::vec3 from = glm::mix(top, leaderEnd, t);
            const float ra = std::min(0.42f, 0.8f * (0.75f - 0.45f * t)) * trunkR;
            tube(v, from, glm::mix(from, clusters[k].centre, 0.85f), ra, trunkR * 0.12f, 5, bark);
        }
    }
    addCrown(v, clusters, crownC, lod, seed, leafy);
    return v;
}

std::vector<Vertex> liveOak(std::uint64_t seed, int lod) {
    Rng r(seed);
    // Spreading, but not wider than about twice its height.
    const float height = r.uniform(10.0f, 13.0f), spread = r.uniform(6.5f, 8.0f);
    const float trunkR = r.uniform(0.45f, 0.6f), trunkTop = r.uniform(2.0f, 3.0f);
    const glm::vec3 top(r.uniform(-0.3f, 0.3f), trunkTop, r.uniform(-0.3f, 0.3f));
    const glm::vec3 crownC(0.0f, height - 3.0f, 0.0f);
    std::vector<Cluster> clusters{{{0.0f, height - 2.2f, 0.0f}, {spread * 0.5f, 1.8f, spread * 0.5f}}};
    const Brush bark{Material::Bark, {0.85f, 0.85f, 0.8f}, 0};
    std::vector<Vertex> v;
    const int sides = 9;
    tube(v, {0, -0.4f, 0}, {0, 0.6f, 0}, trunkR * 1.5f, trunkR, sides, bark);
    tube(v, {0, 0.6f, 0}, top, trunkR, trunkR * 0.85f, sides, bark, 1.0f);
    knot(v, top, trunkR * 0.9f, bark);  // closes the trunk's top

    // Great limbs reaching out low and wide, each bending once; leaf clusters along them.
    const int limbs = r.range(4, 6);
    const float a0 = r.uniform(0.0f, 2.0f * kPi);
    Rng moss(rng::hash(seed, 4));
    for (int k = 0; k < limbs; ++k) {
        const float a = a0 + 2.0f * kPi * (float(k) + r.uniform(-0.25f, 0.25f)) / float(limbs);
        const glm::vec3 p0 = top - glm::vec3(0, r.uniform(0.2f, 0.9f), 0);  // inside the trunk
        const glm::vec3 p1 = p0 + horizontal(a) * spread * r.uniform(0.4f, 0.5f) +
                             glm::vec3(0, r.uniform(1.5f, 3.0f), 0);
        const glm::vec3 p2 = p1 + horizontal(a + r.uniform(-0.4f, 0.4f)) * spread * r.uniform(0.4f, 0.5f) +
                             glm::vec3(0, r.uniform(0.8f, 2.5f), 0);
        tube(v, p0, p1, trunkR * 0.55f, trunkR * 0.32f, sides - 2, bark);
        tube(v, p1, p2, trunkR * 0.32f, trunkR * 0.1f, sides - 3, bark);
        if (lod == 0) knot(v, p1, trunkR * 0.36f, bark);
        const float s = r.uniform(0.85f, 1.15f);
        clusters.push_back({p2 + glm::vec3(0, 0.6f, 0), glm::vec3(3.2f, 1.7f, 3.2f) * s});
        clusters.push_back({p1 + glm::vec3(0, 1.6f, 0), glm::vec3(2.8f, 1.6f, 2.8f) * s});
        if (lod > 0) continue;
        // Spanish moss hanging from the limb.
        for (int m = 0; m < 3; ++m) {
            const glm::vec3 at = glm::mix(p1, p2, moss.uniform(0.0f, 0.9f)) - glm::vec3(0, 0.15f, 0);
            const float len = moss.uniform(1.0f, 2.2f), w = moss.uniform(0.5f, 0.8f);
            const glm::vec3 side = horizontal(moss.uniform(0.0f, 2.0f * kPi)) * w;
            const glm::vec3 n = glm::normalize(glm::cross(side, glm::vec3(0, 1, 0)) + glm::vec3(0, 0.6f, 0));
            const Brush b{Material::Leaves, {4.0f, 2.4f, 7.0f},
                          kMoss | (std::uint32_t(moss.below(1u << 20)) << 8)};
            const glm::vec3 q[4] = {at - side - glm::vec3(0, len, 0), at + side - glm::vec3(0, len, 0),
                                    at + side, at - side};
            const glm::vec2 t[4] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
            for (int i : {0, 1, 2, 0, 2, 3}) vertex(v, q[i], n, t[i], b);
        }
    }
    const Leafy leafy{kSmallLeaves, {0.75f, 0.85f, 0.7f}, 24, 1.05f, 0.4f, 0};
    if (lod > 0) {  // the flat top and each limb's outer cluster
        std::vector<Cluster> far{clusters[0]};
        for (std::size_t k = 1; k < clusters.size(); k += 2) far.push_back(clusters[k]);
        return farTree(seed, top, trunkR, far, crownC, bark, leafy);
    }
    addCrown(v, clusters, crownC, lod, seed, leafy);
    return v;
}

std::vector<Vertex> palmTree(std::uint64_t seed, int lod) {
    Rng r(seed);
    const float height = r.uniform(7.0f, 12.0f), trunkR = r.uniform(0.19f, 0.25f);
    const glm::vec3 lean = horizontal(r.uniform(0.0f, 2.0f * kPi)) * r.uniform(0.4f, 1.8f);
    std::vector<Vertex> v;
    const Brush bark{Material::Bark, {1.5f, 1.35f, 1.15f}, 0};
    const int segs = 4, sides = lod == 0 ? 6 : 5;
    auto at = [&](float t) { return glm::vec3(0, (height + 0.4f) * t - 0.4f, 0) + lean * t * t; };
    for (int i = 0; i < segs; ++i) {
        const float t0 = float(i) / segs, t1 = float(i + 1) / segs;
        tube(v, at(t0), at(t1), trunkR * (1.15f - 0.3f * t0), trunkR * (1.15f - 0.3f * t1), sides,
             bark, t0 * height);
    }
    const glm::vec3 top = at(1.0f);
    Rng boot(rng::hash(seed, 5));
    blob(v, top + glm::vec3(0, 0.1f, 0), {0.5f, 0.75f, 0.5f}, 0, 0.3f, boot, top,
         {Material::Bark, {1.3f, 0.95f, 0.6f}, 0});

    // Fronds: drooping strips folded into a shallow V along the rib.
    const int fronds = lod == 0 ? r.range(16, 20) : 10;
    for (int k = 0; k < fronds; ++k) {
        const float a = 2.0f * kPi * (float(k) + r.uniform(-0.3f, 0.3f)) / float(fronds);
        const float e = r.uniform(-0.45f, 0.9f), len = r.uniform(3.2f, 4.5f);
        const float droop = r.uniform(0.45f, 0.75f), w = r.uniform(0.8f, 1.0f);
        const glm::vec3 h = horizontal(a);
        const int n = lod == 0 ? 4 : 3;
        auto point = [&](float t) {
            return top + h * (len * t * std::cos(e)) +
                   glm::vec3(0, len * t * std::sin(e) - droop * len * t * t, 0);
        };
        const glm::vec3 side = glm::normalize(glm::cross(h, glm::vec3(0, 1, 0))) * w;
        const Brush b{Material::Leaves, glm::vec3(1.15f, 1.15f, 0.8f) * r.uniform(0.85f, 1.1f),
                      kFrond};
        for (int i = 0; i < n; ++i) {
            const float t0 = float(i) / n, t1 = float(i + 1) / n;
            const glm::vec3 a0 = point(t0), a1 = point(t1);
            const glm::vec3 nrm = glm::normalize(glm::cross(side, a1 - a0) + glm::vec3(0, 0.4f, 0));
            const glm::vec3 fold(0, -0.18f * w, 0);
            // Left half (uv.y 0..0.5) and right half (0.5..1), edges lower than the rib.
            for (const float s : {-1.0f, 1.0f}) {
                const glm::vec3 q[4] = {a0 + side * s + fold, a1 + side * s + fold, a1, a0};
                const float y = s < 0 ? 0.0f : 1.0f;
                const glm::vec2 t[4] = {{t0, y}, {t1, y}, {t1, 0.5f}, {t0, 0.5f}};
                for (int j : {0, 1, 2, 0, 2, 3}) vertex(v, q[j], nrm, t[j], b);
            }
        }
    }
    return v;
}

std::vector<Vertex> pineTree(std::uint64_t seed, int lod) {
    Rng r(seed);
    const float height = r.uniform(12.0f, 18.0f), trunkR = r.uniform(0.2f, 0.3f);
    const float base = height * r.uniform(0.18f, 0.3f), r0 = height * r.uniform(0.15f, 0.2f);
    std::vector<Vertex> v;
    const Brush bark{Material::Bark, {1.1f, 0.8f, 0.65f}, 0};
    if (lod > 0) {  // far: a trunk in a dark cone, wearing four tiers of needle shells
        tube(v, {0, -0.4f, 0}, {0, base, 0}, trunkR * 1.2f, trunkR, 4, bark);
        const glm::vec3 tint(0.55f, 0.75f, 0.7f);
        tube(v, {0, base - 0.3f, 0}, {0, height * 0.95f, 0}, (r0 + 0.5f) * 0.65f, 0.05f, 6,
             {Material::Leaves, tint * 0.4f, kSolid});
        Rng c(rng::hash(seed, 6));
        const float tier = (height - base) / 4.0f;
        for (int k = 0; k < 4; ++k) {
            const float f = (float(k) + 0.5f) / 4.0f, rad = (r0 + 0.5f) * (1.0f - f) + 0.3f;
            const glm::vec3 centre(0.0f, base + (height - base) * f, 0.0f);
            shell(v, centre, {rad, tier * 0.75f, rad}, 0, 0.3f, c, centre - glm::vec3(0, 1, 0),
                  {Material::Leaves, tint * 0.9f, kNeedleShell});
        }
        return v;
    }
    tube(v, {0, -0.4f, 0}, {0, height * 0.97f, 0}, trunkR * 1.2f, 0.04f, 8, bark);
    // Tiers of needle masses, narrowing to the tip.
    const int tiers = r.range(10, 13);
    Rng c(rng::hash(seed, 6));
    for (int i = 0; i < tiers; ++i) {
        const float t = float(i) / float(tiers);
        const float y = base + (height - base - 1.0f) * t + c.uniform(-0.2f, 0.2f);
        const float rad = r0 * (1.0f - t) + 0.4f;
        const glm::vec3 centre(c.uniform(-0.2f, 0.2f), y, c.uniform(-0.2f, 0.2f));
        const glm::vec3 radii(rad, 0.45f + 0.1f * rad, rad);
        const glm::vec3 shadeAt(0.0f, y - 1.0f, 0.0f);
        const glm::vec3 tint = glm::vec3(0.55f, 0.75f, 0.7f) * c.uniform(0.85f, 1.1f);
        shell(v, centre - glm::vec3(0, 0.2f, 0), radii * glm::vec3(0.64f, 1.0f, 0.64f), 0, 0.3f, c, shadeAt,
              {Material::Leaves, tint * 0.75f, kNeedleShell});
        leafCards(v, centre, radii, 8 + int(rad * 4.5f), 2.0f, c, shadeAt, {Material::Leaves, tint, kNeedles});
    }
    return v;
}

}  // namespace gen
