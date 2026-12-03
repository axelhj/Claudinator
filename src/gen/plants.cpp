#include "gen/plants.hpp"

#include "gen/bush.hpp"
#include "gen/car.hpp"
#include "gen/plant_parts.hpp"
#include "gen/square.hpp"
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

// The coarsest tree mesh models the LOD 0 crown's span and mean leaf colour.
// Broad leaves have rounded shoulders; pines and palms keep a single ring.
std::vector<Vertex> farthestTree(Model m) {
    const std::vector<Vertex> lod0 = plantMesh(m, 0);
    float y0 = 1e9f, y1 = -1e9f, r = 0.0f, trunk = 0.0f;
    glm::vec3 leaf(0.0f), bark(0.0f);
    int leaves = 0, barks = 0;
    for (const Vertex& v : lod0) {
        const float d = glm::length(glm::vec2(v.pos.x, v.pos.z));
        if (v.material == std::uint32_t(Material::Leaves)) {
            y0 = std::min(y0, v.pos.y), y1 = std::max(y1, v.pos.y), r = std::max(r, d);
            leaf += v.color, ++leaves;
        } else {
            if (v.pos.y < 1.0f) trunk = std::max(trunk, d);
            bark += v.color, ++barks;
        }
    }
    if (leaves == 0) return {};
    leaf /= float(leaves), bark = barks > 0 ? bark / float(barks) : leaf;
    const bool pine = m >= Model::PineA && m <= Model::PineC;
    r *= pine ? 0.85f : 0.75f;  // the span's outer leaves are sparse
    std::vector<Vertex> v;
    const auto tri = [&](glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 centre, glm::vec3 color, Material mat) {
        for (const glm::vec3 p : {a, b, c})
            v.push_back({p, glm::normalize(p - centre + glm::vec3(0.0f, 0.3f * r, 0.0f)), {p.x + p.z, p.y}, color,
                         std::uint32_t(mat), 0u});
    };
    const bool rounded = m <= Model::LiveOakB;
    const float ring = pine ? y0 : glm::mix(y0, y1, rounded ? 0.31f : 0.42f);
    const glm::vec3 top(0.0f, y1, 0.0f), bottom(0.0f, pine ? y0 + 0.15f * (y1 - y0) : y0, 0.0f);
    const glm::vec3 centre(0.0f, glm::mix(y0, y1, pine ? 0.3f : 0.5f), 0.0f);
    const auto around = [](int k, float radius, float y) {
        const float a = float(k) * 1.0471976f;
        return glm::vec3(radius * std::cos(a), y, radius * std::sin(a));
    };
    for (int k = 0; k < 6; ++k) {  // ccw seen from outside
        const glm::vec3 a = around(k, r, ring), b = around(k + 1, r, ring);
        if (rounded) {
            const float shoulder = glm::mix(y0, y1, 0.79f);
            const glm::vec3 c = around(k, r * 0.81f, shoulder), d = around(k + 1, r * 0.81f, shoulder);
            tri(a, c, b, centre, leaf, Material::Leaves);
            tri(b, c, d, centre, leaf, Material::Leaves);
            tri(c, top, d, centre, leaf, Material::Leaves);
        } else {
            tri(a, top, b, centre, leaf, Material::Leaves);
        }
        tri(b, bottom, a, centre, leaf, Material::Leaves);
    }
    trunk = std::max(trunk, 0.15f);
    for (int k = 0; k < 3; ++k) {
        const float a0 = float(k) * 2.0943951f, a1 = a0 + 2.0943951f;
        const glm::vec3 p0(trunk * std::cos(a0), -0.3f, trunk * std::sin(a0)), p1(trunk * std::cos(a1), -0.3f, trunk * std::sin(a1));
        const glm::vec3 q0(p0.x * 0.6f, y0 + 0.5f, p0.z * 0.6f), q1(p1.x * 0.6f, y0 + 0.5f, p1.z * 0.6f);
        const glm::vec3 axis(0.0f, (y0 + 0.5f) * 0.5f, 0.0f);
        tri(p0, q0, p1, axis, bark, Material::Bark);
        tri(p1, q0, q1, axis, bark, Material::Bark);
    }
    return v;
}

}  // namespace

float crownRadius(Model m) {
    static const std::array<float, kFirstBush> radii = [] {
        std::array<float, kFirstBush> out{};
        for (int i = 0; i < kFirstBush; ++i) out[std::size_t(i)] = impostorFrame(plantMesh(Model(i), 0)).radius;
        return out;
    }();
    return int(m) < kFirstBush ? radii[std::size_t(m)] : 0.0f;
}

ImpostorFrame impostorFrame(const std::vector<Vertex>& lod0) {
    ImpostorFrame f{0.0f, 1e9f, -1e9f};
    for (const Vertex& v : lod0) {
        f.radius = std::max({f.radius, std::abs(v.pos.x), std::abs(v.pos.z)});
        f.bottom = std::min(f.bottom, v.pos.y);
        f.top = std::max(f.top, v.pos.y);
    }
    return f;
}

std::vector<Vertex> plantMesh(Model m, int lod) {
    if (lod == 2) return hasImpostor(m) ? farthestTree(m) : std::vector<Vertex>{};
    // Palms keep billboards far away (fronds); other trees have coarse meshes of their own.
    if (lod > 0 && (m == Model::PalmA || m == Model::PalmB || m == Model::PalmC)) return billboard(m);
    if (isCar(m)) return carMesh(m, lod);
    if (m == Model::Bench) {  // facing +z
        std::vector<Vertex> out;
        MeshBuilder b(out);
        bench(b, glm::vec3(0.0f), {0.0f, 1.0f}, lod);
        return out;
    }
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
        case Model::CropStalks: return cropStalks(83, lod);
        case Model::CropHead: return cropHead(84, lod);
        default: return {};
    }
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

}  // namespace gen
