#include "gen/plants.hpp"

#include "gen/tree.hpp"

#include <algorithm>
#include <cmath>
#include <tuple>

namespace gen {
namespace {

glm::ivec2 chunkOf(glm::vec3 p) {
    return {int(std::floor(p.x / kPlantChunk)), int(std::floor(p.z / kPlantChunk))};
}

}  // namespace

std::vector<Vertex> plantMesh(Model m, int lod) {
    switch (m) {
        case Model::BroadleafA: return broadleafTree(11, lod);
        case Model::BroadleafB: return broadleafTree(12, lod);
        case Model::BroadleafC: return broadleafTree(13, lod);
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
    for (int m = 0; m < kModelCount; ++m) {
        const float x = (float(m) - 0.5f * float(kModelCount - 1)) * 11.0f;
        out.push_back({Model(m), {x, 0.0f, 44.0f + 2.0f * float(m % 2)}, 0.7f * float(m), 1.0f,
                       glm::vec3(1.0f)});
    }
    return out;
}

}  // namespace gen
