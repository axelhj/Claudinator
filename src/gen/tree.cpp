#include "gen/tree.hpp"

#include "gen/plant_parts.hpp"
#include "rng.hpp"

#include <cmath>

namespace gen {

using namespace plant;

namespace {

struct Cluster {
    glm::vec3 centre;
    float radius;
};

}  // namespace

std::vector<Vertex> broadleafTree(std::uint64_t seed, int lod) {
    Rng r(seed);
    const float height = r.uniform(8.0f, 12.0f);
    const float trunkTop = height * r.uniform(0.22f, 0.3f);
    const float trunkR = r.uniform(0.17f, 0.26f);
    const glm::vec3 lean(r.uniform(-0.35f, 0.35f), 0.0f, r.uniform(-0.35f, 0.35f));
    const glm::vec3 crownR(height * r.uniform(0.36f, 0.46f), (height - trunkTop) * 0.5f, 0.0f);
    const glm::vec3 radii(crownR.x, crownR.y, crownR.x * r.uniform(0.85f, 1.0f));
    const glm::vec3 crownC = glm::vec3(0.0f, trunkTop + radii.y, 0.0f) + lean * 1.4f;
    const glm::vec3 top = glm::vec3(0.0f, trunkTop, 0.0f) + lean;

    // Leaf clusters: one filling the middle, the rest round the upper and outer crown.
    std::vector<Cluster> clusters{{crownC, 0.62f * std::min(radii.x, radii.y)}};
    const int n = r.range(9, 12);
    const float mean = (radii.x + radii.y + radii.z) / 3.0f;
    for (int k = 0; k < n; ++k) {
        glm::vec3 d = k == 0 ? glm::vec3(0, 1, 0) : randomDir(r);
        d.y = d.y * 0.8f + 0.2f;  // fewer underneath
        d = glm::normalize(d);
        clusters.push_back({crownC + d * radii * r.uniform(0.45f, 0.68f), mean * r.uniform(0.38f, 0.5f)});
    }

    std::vector<Vertex> v;
    const Brush bark{Material::Bark, glm::vec3(1.0f), 0};
    const int sides = lod == 0 ? 8 : 5;
    tube(v, {0, -0.4f, 0}, {0, 0.5f, 0}, trunkR * 1.4f, trunkR, sides, bark);
    tube(v, {0, 0.5f, 0}, top, trunkR, trunkR * 0.75f, sides, bark, 0.9f);
    tube(v, top, crownC + lean * 0.5f, trunkR * 0.75f, trunkR * 0.3f, sides - 2, bark);
    Rng leaves(rng::hash(seed, 1));
    for (std::size_t k = 0; k < clusters.size(); ++k) {
        const Cluster& c = clusters[k];
        if (lod == 0 && k > 0) {
            const glm::vec3 from = glm::mix(top, crownC, leaves.uniform(0.0f, 0.6f));
            tube(v, from, glm::mix(from, c.centre, 0.85f), trunkR * 0.42f, trunkR * 0.12f, 5, bark);
        }
        const float shade = leaves.uniform(0.85f, 1.1f);
        const Brush mass{Material::Leaves, glm::vec3(lod == 0 ? 0.45f : 0.95f) * shade, kSolid};
        const glm::vec3 rr(c.radius * (lod == 0 ? 0.62f : 1.0f));
        Rng shape(rng::hash(seed, 2, int(k)));
        blob(v, c.centre, rr, 1, 0.35f, shape, crownC, mass);
        if (lod > 0) continue;
        const Brush cards{Material::Leaves, glm::vec3(shade), kBroadleaf};
        leafCards(v, c.centre, glm::vec3(c.radius), 22, c.radius * 1.0f, shape, crownC, cards);
    }
    return v;
}

}  // namespace gen
