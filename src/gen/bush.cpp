#include "gen/bush.hpp"
#include "gen/grass.hpp"

#include "gen/plant_parts.hpp"
#include "rng.hpp"

#include <array>
#include <cmath>

namespace gen {

using namespace plant;

namespace {

constexpr float kPi = 3.14159265f;

std::vector<Cluster> bushClusters(Rng& r, float& size) {
    size = r.uniform(0.5f, 0.85f);
    const int n = r.range(3, 5);
    std::vector<Cluster> out;
    for (int k = 0; k < n; ++k) {
        const float a = r.uniform(0.0f, 2.0f * kPi), d = size * r.uniform(0.0f, 0.8f);
        const float rk = size * r.uniform(0.6f, 0.9f);
        out.push_back({{std::cos(a) * d, rk * 0.8f, std::sin(a) * d}, {rk, rk * 0.85f, rk}});
    }
    return out;
}

                                                                                             
// Match the planted crown's off-centre envelope during the 74-106 m
// crossfade. A single cutout shell shades the whole shrub from every angle.
std::vector<Vertex> distantBush(const std::vector<Vertex>& close, Rng& r, glm::vec3 tint) {
    glm::vec3 lo(0.f,-.13f,0.f), hi(0.f);
    for (const auto& p : close) {
        lo = glm::min(lo, p.pos);
        hi = glm::max(hi, p.pos);
    }
    const auto centre = (hi + lo) * .5f;
    std::vector<Vertex> v;
    shell(v, centre, (hi - lo) * .55f, 0, .28f, r, centre, {Material::Leaves, tint * .86f, kLeafShell});
    glm::vec3 first = hi, last = lo;
    for (const auto& p : v) {
        first = glm::min(first, p.pos);
        last = glm::max(last, p.pos);
    }
    // Reserve the outer 5% for individual, sparse leaf tips.
    for (auto& p : v)
        p.pos = glm::mix(lo, hi, .05f + .90f * (p.pos - first) / (last - first));
    return v;
}

void twigs(std::vector<Vertex>& v, const std::vector<Cluster>& clusters, Rng& r) {
    const Brush bark{Material::Bark, {0.9f, 0.8f, 0.7f}, 0};
    for (const Cluster& c : clusters)
        for (int k = 0; k < 2; ++k) {
            const glm::vec3 base(r.uniform(-0.1f, 0.1f), -0.05f, r.uniform(-0.1f, 0.1f));
            const glm::vec3 tip = c.centre + randomDir(r) * c.radii * 0.7f;
            tube(v, base, tip, 0.025f, 0.008f, 3, bark);
        }
}

}              

std::vector<Vertex> roundBush(std::uint64_t seed, int lod) {
    if (lod > 1) return {};
    Rng r(seed);
    float size = 0.0f;
    const std::vector<Cluster> clusters = bushClusters(r, size);
    constexpr glm::vec3 leaves(.9f, 1.f, .8f);
    std::vector<Vertex> v;
    twigs(v, clusters, r);
    addCrown(v, clusters, {0.0f, size * 0.4f, 0.0f}, 0, seed, {kBroadleaf, leaves, 16, 1.25f, 0.5f, 0});
    if (lod) return distantBush(v, r, leaves);
    return v;
}

std::vector<Vertex> azalea(std::uint64_t seed, int lod) {
    if (lod > 1) return {};
    Rng r(seed);
    float size = 0.0f;
    const std::vector<Cluster> clusters = bushClusters(r, size);
    constexpr glm::vec3 leaves(.8f, .9f, .7f);
    const glm::vec3 shadeCentre(0.0f, size * 0.4f, 0.0f);
    std::vector<Vertex> v;
    twigs(v, clusters, r);
    addCrown(v, clusters, shadeCentre, 0, seed, {kBroadleaf, leaves, 12, 1.25f, 0.5f, 0});
                                                               
    constexpr std::array<glm::vec3, 4> kColours{{{0.75f, 0.22f, 0.4f},
                                                 {0.8f, 0.78f, 0.74f},
                                                 {0.62f, 0.05f, 0.07f},
                                                 {0.58f, 0.09f, 0.42f}}};
    const glm::vec3 colour = kColours[r.below(4)];
    Rng f(rng::hash(seed, 9));
    for (const Cluster& c : clusters)
        leafCards(v, c.centre, c.radii * 1.02f, 12, (c.radii.x + c.radii.y) * 0.6f, f,
                  shadeCentre, {Material::Leaves, colour * f.uniform(0.85f, 1.1f), kFlowers});
    if (lod) return distantBush(v, r, leaves);
    return v;
}

std::vector<Vertex> palmetto(std::uint64_t seed, int lod) {
    if (lod > 0) return {};
    Rng r(seed);
    std::vector<Vertex> v;
    const int stalks = r.range(7, 11);
    for (int k = 0; k < stalks; ++k) {
        const float a = 2.0f * kPi * (float(k) + r.uniform(-0.3f, 0.3f)) / float(stalks);
        const float e = r.uniform(0.55f, 1.25f), len = r.uniform(0.5f, 1.0f);
        const glm::vec3 h(std::cos(a), 0.0f, std::sin(a));
        const glm::vec3 dir = h * std::cos(e) + glm::vec3(0, std::sin(e), 0);
        const glm::vec3 tip = dir * len;
        tube(v, {0, -0.1f, 0}, tip, 0.02f, 0.012f, 3, {Material::Bark, {1.2f, 1.1f, 0.8f}, 0});
                                                                                            
                                  
        const float size = r.uniform(0.9f, 1.25f);
        const glm::vec3 right = glm::normalize(glm::cross(dir, glm::vec3(0, 1, 0))) * (size * 0.5f);
        const glm::vec3 up = glm::normalize(dir + glm::vec3(0, 0.35f, 0)) * size;
        const glm::vec3 n = glm::normalize(glm::cross(right, up) + glm::vec3(0, 0.5f, 0));
        const Brush b{Material::Leaves, glm::vec3(1.0f, 1.12f, 0.85f) * r.uniform(0.85f, 1.1f),
                      kFan | (std::uint32_t(r.below(1u << 20)) << 8)};
        const glm::vec3 q[4] = {tip - right, tip + right, tip + right + up, tip - right + up};
        const glm::vec2 t[4] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
        for (int i : {0, 1, 2, 0, 2, 3}) vertex(v, q[i], n, t[i], b);
    }
    return v;
}

std::vector<Vertex> grassTuft(std::uint64_t seed, int lod) {
    if (lod > 1) return {};
    Rng r(seed);
    std::vector<Vertex> v;
    // All parallel layers share the fixed azimuth assigned at planting.
    const bool singleLayer = lod == 1;
    const float h = r.uniform(0.23f, 0.32f), w = r.uniform(0.78f, 0.96f);
    const glm::vec2 t[4] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    const auto strip = [&](float x, float z, float half, float tip, std::uint32_t tier) {
        const Brush brush{Material::Leaves, {1.47f, 1.40f, 1.30f},
                          kGrassStrands | tier | (r.below(1u << 20) << 8)};
        const glm::vec3 q[4] = {{x-half, -0.035f, z}, {x+half, -0.035f, z},
                                {x+half, tip, z}, {x-half, tip, z}};
        for (int i : {0, 1, 2, 0, 2, 3}) vertex(v, q[i], {0, 1, 0}, t[i], brush);
    };
    const int layers = singleLayer ? 1 : int(kGrassRows);
    for (int k = 0; k < layers; ++k) {
        const float z = (float(k) - 0.5f * float(layers - 1)) * 0.18f;
        const float x = r.uniform(-0.09f, 0.09f);
        strip(x, z, w, h * r.uniform(0.95f, 1.12f), 0);
    }
    if (singleLayer) return v;
    // Six staggered rows of short, fine strips fill space between existing
    // roots. Each retains the entire baked blade pattern. Stagger the
    // three pieces in depth to keep overlaps off the same plane.
    constexpr float rows[] = {-.36f,-.09f,.27f,.36f,.09f,-.27f};
    static_assert(std::size(rows)*3 == 2*kGrassExtra);
    for (std::size_t row=0; row<std::size(rows); ++row) {
        const int phase = r.range(0,2);
        for (int col=0; col<3; ++col) {
            const float x = .35f*(col-1) + r.uniform(-.041f,.041f);
            const float z = rows[row] + .023f*((col+phase)%3-1) + r.uniform(-.007f,.007f);
            const float half = r.uniform(.225f,.276f);
            strip(x,z,half,h*r.uniform(.76f,1.08f),row < 3 ? kGrassOuter : kGrassInner);
        }
    }
    return v;
}

                                                                               
constexpr std::uint32_t kNearOnly = 128u;

std::vector<Vertex> reedClump(std::uint64_t seed, int lod) {
    if (lod > 0) return {};
    Rng r(seed);
    std::vector<Vertex> reeds;
    Rng bladeRng(seed);
    const float h = bladeRng.uniform(0.23f, 0.36f), w = 0.64f;
    const glm::vec3 root(0, -0.05f, 0), tip(0, h, 0);
    const glm::vec2 t[4] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    for (int k = 0; k < 3; ++k) {
        const float angle = float(k) * kPi / 3.0f;
        const glm::vec3 side(w * std::cos(angle), 0.0f, w * std::sin(angle));
        const Brush brush{Material::Leaves, {1.47f, 1.40f, 1.30f},
                          kBlades | (bladeRng.below(1u << 20) << 8)};
        const glm::vec3 q[4] = {root - side, root + side, tip + side, tip - side};
        for (int i : {0, 1, 2, 0, 2, 3}) vertex(reeds, q[i], {0, 1, 0}, t[i], brush);
    }

    for (Vertex& v : reeds) {
        v.pos *= glm::vec3(0.52f, 2.5f, 0.52f);
        v.color *= glm::vec3(0.71f, 0.99f, 0.69f);
    }
    const Brush head{Material::Leaves, {0.63f, 0.40f, 0.20f}, kSolid | 32u};
    const Brush stem{Material::Leaves, {0.81f, 0.90f, 0.42f}, kSolid | 32u};
    for (int i = 0; i < 6; ++i) {
        const float x = r.uniform(-0.15f, 0.15f), z = r.uniform(-0.15f, 0.15f);
        const glm::vec3 low(x, r.uniform(0.69f, 1.02f), z);
        const glm::vec3 high = low + glm::vec3(0.025f, r.uniform(0.11f, 0.19f), 0.01f);
        // Keep the spike attached when the fine cutout leaves disappear.
        const glm::vec3 base(x*.56f,-.085f,z*.56f);
        tube(reeds,base,low+.09f*(high-low),.013f,.009f,3,stem);
        for (int j=0;j<2;++j) {
            const float a=2.4f*float(i)+float(j)*kPi;
            const glm::vec3 lean(std::cos(a),0.f,std::sin(a));
            const glm::vec3 side(-lean.z*.023f,0.f,lean.x*.023f);
            const auto peak=base+lean*bladeRng.uniform(.15f,.34f)+glm::vec3(0,bladeRng.uniform(.51f,.83f),0);
            for (const auto q:{base-side,base+side,peak}) vertex(reeds,q,{0,1,0},{},stem);
        }
        for (const glm::vec3 side : {glm::vec3(0.018f, 0, 0), glm::vec3(0, 0, 0.018f)}) {
            const glm::vec3 q[4] = {low - side, low + side, high + side, high - side};
            for (const int k : {0, 1, 2, 0, 2, 3}) vertex(reeds, q[k], {0, 1, 0}, {}, head);
        }
    }
    return reeds;
}

std::vector<Vertex> cropStalks(std::uint64_t seed, int lod) {
    if (lod > 1) return {};
    Rng r(seed);
    std::vector<Vertex> v;
    for (int row = 0; row < (lod == 0 ? 2 : 1); ++row)
        for (int k = 0; k < (lod == 0 ? 3 : 1); ++k) {                                                          
            const float z = float(row) * 0.6667f + (k == 2 ? 0.0f : (k == 0 ? -0.07f : 0.07f));
            const float half = k == 2 ? 0.25f : 0.55f, h = r.uniform(0.72f, 0.88f), x0 = k == 1 ? 0.2f : 0.0f;
            const glm::vec3 side = k == 2 ? glm::vec3(0, 0, half) : glm::vec3(half, 0, 0), c(x0, 0, z);
            const glm::vec3 out = glm::normalize(glm::cross(side, glm::vec3(0, 1, 0)));
            const glm::vec3 n = glm::normalize(glm::vec3(0, 1, 0) + 0.3f * out);
            const Brush b{Material::Leaves, {1.55f, 1.35f, 1.45f}, kBlades | 32u | (lod == 1 ? 64u : 0u) | (std::uint32_t(r.below(1u << 20)) << 8)};
            const glm::vec3 q[4] = {c - side + glm::vec3(0, -0.05f, 0), c + side + glm::vec3(0, -0.05f, 0),
                                    c + side + glm::vec3(0, h, 0), c - side + glm::vec3(0, h, 0)};
            const glm::vec2 t[4] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
            for (int i : {0, 1, 2, 0, 2, 3}) vertex(v, q[i], n, t[i], b);
        }
    return v;
}

std::vector<Vertex> cropHead(std::uint64_t seed, int lod) {
    if (lod > 1) return {};
    if (lod == 1) {
        auto cards = cropStalks(seed, 1);
        for (auto& v : cards) v.pos *= .35f;
        return cards;
    }
    Rng r(seed);
    std::vector<Vertex> v;
                                                        
    const Brush head{Material::Leaves, {1.6f, 1.75f, 1.2f}, kSolid | kNearOnly};
    const float rad = 0.16f, h = 0.2f;
    const auto dome = [&](float a, float e) {
        return glm::vec3(std::cos(a) * std::cos(e) * rad, std::sin(e) * h, std::sin(a) * std::cos(e) * rad);
    };
    for (int i = 0; i < 8; ++i)
        for (int j = 0; j < 3; ++j) {
            const float a0 = float(i) * kPi / 4.0f, a1 = a0 + kPi / 4.0f, e0 = float(j) * kPi / 6.0f, e1 = e0 + kPi / 6.0f;
            const glm::vec3 q[4] = {dome(a0, e0), dome(a1, e0), dome(a1, e1), dome(a0, e1)};
            for (int t : {0, 2, 1, 0, 3, 2}) {
                const glm::vec3 p = q[t];
                vertex(v, p - glm::vec3(0, 0.03f, 0), glm::normalize(p / glm::vec3(rad, h, rad) / glm::vec3(rad, h, rad)),
                       glm::vec2(p.x, p.z) * 4.0f, head);
            }
        }
                                                  
    const Brush leaf{Material::Leaves, {1.3f, 1.5f, 1.05f}, kBroadleaf | kNearOnly | (std::uint32_t(r.below(1u << 20)) << 8)};
    for (int k = 0; k < 5; ++k) {
        const float a = float(k) * 2.0f * kPi / 5.0f + r.uniform(-0.3f, 0.3f);
        const glm::vec3 d(std::cos(a), 0.0f, std::sin(a)), s(-d.z, 0.0f, d.x);
        const glm::vec3 in = d * 0.06f + glm::vec3(0, 0.0f, 0), out = d * 0.3f + glm::vec3(0, r.uniform(0.1f, 0.18f), 0);
        const glm::vec3 n = glm::normalize(glm::vec3(0, 1, 0) - d * 0.4f);
        const glm::vec3 q[4] = {in - s * 0.06f, in + s * 0.06f, out + s * 0.14f, out - s * 0.14f};
        const glm::vec2 t[4] = {{0.35f, 0}, {0.65f, 0}, {1, 1}, {0, 1}};
        for (int i : {0, 1, 2, 0, 2, 3}) vertex(v, q[i], n, t[i], leaf);
    }
    return v;
}

}                  
