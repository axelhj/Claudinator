#include "gen/plants.hpp"

#include "gen/bush.hpp"
#include "gen/plant_parts.hpp"
#include "gen/tree.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <tuple>

namespace gen {
namespace {

glm::ivec2 chunkOf(glm::vec3 p) {
    return {int(std::floor(p.x / kPlantChunk)), int(std::floor(p.z / kPlantChunk))};
}

std::vector<Vertex> billboard(Model m) {
    const ImpostorFrame f = impostorFrame(plantMesh(m, 0));
    const float r = f.radius, b = f.bottom, t = f.top, y = b + kImpostorTopAt * (t - b);
    std::vector<Vertex> v;
    const auto quad = [&](const std::array<glm::vec3, 4>& q, glm::vec3 n, std::uint32_t layer) {
        const plant::Brush brush{Material::Impostor, glm::vec3(1.0f), layer};
        const glm::vec2 uv[4] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
        for (int i : {0, 1, 2, 0, 2, 3}) plant::vertex(v, q[std::size_t(i)], n, uv[i], brush);
    };
    const std::uint32_t side = 2u * std::uint32_t(m);
    quad({{{-r, b, 0}, {r, b, 0}, {r, t, 0}, {-r, t, 0}}}, {0, 0, 1}, side);
    quad({{{-r, y, r}, {r, y, r}, {r, y, -r}, {-r, y, -r}}}, {0, 1, 0}, side + 1u);
    return v;
}

}  // namespace

ImpostorFrame impostorFrame(const std::vector<Vertex>& lod0) {
    ImpostorFrame f{0.0f, 1e9f, -1e9f};
    for (const Vertex& v : lod0) {
        f.radius = std::max({f.radius, std::abs(v.pos.x), std::abs(v.pos.z)});
        f.bottom = std::min(f.bottom, v.pos.y);
        f.top = std::max(f.top, v.pos.y);
    }
    return f;
}

bool isCutout(const Vertex& v) {
    return v.material == std::uint32_t(Material::Impostor) ||
           (v.material == std::uint32_t(Material::Leaves) && (v.windowId & 15u) != 0u);
}

std::size_t opaqueCount(const std::vector<Vertex>& mesh) {
    std::size_t k = 0;
    while (k + 2 < mesh.size() && !isCutout(mesh[k])) k += 3;
    return std::min(k, mesh.size());
}

namespace {
std::vector<Vertex> modelMesh(Model m, int lod) {
    if (lod > 0 && hasImpostor(m)) return billboard(m);
    switch (m) {
        case Model::BroadleafA: return broadleafTree(11, lod);
        case Model::BroadleafB: return broadleafTree(12, lod);
        case Model::BroadleafC: return broadleafTree(13, lod);
        case Model::LiveOakA: return liveOak(21, lod);
        case Model::LiveOakB: return liveOak(22, lod);
        case Model::PalmA: return palmTree(31, lod);
        case Model::PalmB: return palmTree(32, lod);
        case Model::PalmC: return palmTree(33, lod);
        case Model::PineA: return pineTree(41, lod);
        case Model::PineB: return pineTree(42, lod);
        case Model::PineC: return pineTree(43, lod);
        case Model::BushA: return roundBush(51, lod);
        case Model::BushB: return roundBush(52, lod);
        case Model::BushC: return roundBush(53, lod);
        case Model::AzaleaA: return azalea(61, lod);
        case Model::AzaleaB: return azalea(64, lod);
        case Model::PalmettoA: return palmetto(71, lod);
        case Model::PalmettoB: return palmetto(72, lod);
        case Model::GrassA: return grassTuft(81, lod);
        case Model::GrassB: return grassTuft(82, lod);
        default: return {};
    }
}
}  // namespace

std::vector<Vertex> plantMesh(Model m, int lod) {
    std::vector<Vertex> v = modelMesh(m, lod);
    std::vector<std::array<Vertex, 3>> tris(v.size() / 3);
    for (std::size_t t = 0; t < tris.size(); ++t) tris[t] = {v[3 * t], v[3 * t + 1], v[3 * t + 2]};
    std::stable_partition(tris.begin(), tris.end(), [](const std::array<Vertex, 3>& t) { return !isCutout(t[0]); });
    for (std::size_t t = 0; t < tris.size(); ++t)
        for (std::size_t k = 0; k < 3; ++k) v[3 * t + k] = tris[t][k];
    return v;
}

bool castsShadow(Model m) { return !isGrass(m); }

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
        if (m >= kFirstBush) {  // bushes in a row in front, 3.5 m apart
            const float x = (float(m - kFirstBush) - 0.5f * float(kModelCount - kFirstBush - 1)) * 3.5f;
            out.push_back({Model(m), {x, 0.0f, 24.0f}, 0.9f * float(m), 1.0f, glm::vec3(1.0f)});
            continue;
        }
        // Trees in two rows (z 34 and 54), 14 m apart along x.
        const int row = m * 2 / kFirstBush, i = m - row * ((kFirstBush + 1) / 2);
        const float x = (float(i) - 2.5f) * 14.0f + 7.0f * float(row);
        out.push_back({Model(m), {x, 0.0f, 34.0f + 20.0f * float(row)}, 0.7f * float(m), 1.0f,
                       glm::vec3(1.0f)});
    }
    return out;
}

}  // namespace gen
