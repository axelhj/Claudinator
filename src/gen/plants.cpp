#include "gen/plants.hpp"

#include "mesh.hpp"

#include <algorithm>
#include <cmath>
#include <tuple>

namespace gen {
namespace {

std::vector<Vertex> testTree(int lod) {
    std::vector<Vertex> v;
    MeshBuilder m(v);
    const int sides = lod == 0 ? 10 : 5;
    m.surface = {Material::Concrete, {0.35f, 0.25f, 0.15f}};
    m.cylinder({0, -0.3f, 0}, 0.18f, 3.3f, sides, false);
    m.surface = {Material::Hedge, {1.0f, 1.0f, 1.0f}};
    m.cone({0, 2.0f, 0}, 1.6f, 4.5f, sides, true);
    return v;
}

glm::ivec2 chunkOf(glm::vec3 p) {
    return {int(std::floor(p.x / kPlantChunk)), int(std::floor(p.z / kPlantChunk))};
}

}  // namespace

std::vector<Vertex> plantMesh(Model m, int lod) {
    switch (m) {
        case Model::TestTree: return testTree(lod);
        default: return {};
    }
}

bool castsShadow(Model) { return true; }

Instances packPlants(std::vector<Plant> plants) {
    const auto key = [](const Plant& p) {
        const glm::ivec2 c = chunkOf(p.pos);
        return std::tuple(int(p.model), c.y, c.x, p.pos.z, p.pos.x);
    };
    std::sort(plants.begin(), plants.end(),
              [&](const Plant& a, const Plant& b) { return key(a) < key(b); });
    Instances out;
    out.data.reserve(plants.size());
    for (const Plant& p : plants) {
        const glm::ivec2 c = chunkOf(p.pos);
        InstanceGroup* g = out.groups.empty() ? nullptr : &out.groups.back();
        if (!g || g->model != p.model || chunkOf(out.data[g->first].pos) != c) {
            out.groups.push_back({p.model, std::uint32_t(out.data.size()), 0, p.pos, p.pos, 0.0f});
            g = &out.groups.back();
        }
        ++g->count;
        g->lo = glm::min(g->lo, p.pos);
        g->hi = glm::max(g->hi, p.pos);
        g->maxScale = std::max(g->maxScale, p.scale);
        out.data.push_back({p.pos, p.yaw, p.tint, p.scale});
    }
    return out;
}

std::vector<Plant> plantShowcase() {
    std::vector<Plant> out;
    for (int m = 0; m < kModelCount; ++m)
        for (int k = 0; k < 3; ++k) {
            const float x = (float(m) - 0.5f * float(kModelCount - 1)) * 9.0f + float(k - 1) * 2.6f;
            out.push_back({Model(m), {x, 0.0f, 46.0f + 3.0f * float(k % 2)}, float(k) * 1.3f,
                           0.85f + 0.15f * float(k), glm::vec3(1.0f)});
        }
    return out;
}

}  // namespace gen
