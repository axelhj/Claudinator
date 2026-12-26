#include "gen/plants.hpp"

#include "gen/bush.hpp"
#include "gen/props.hpp"
#include "gen/car.hpp"
#include "gen/plant_parts.hpp"
#include "gen/square.hpp"
#include "gen/tree.hpp"
#include "gen/vegetation.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <tuple>

namespace gen {
namespace {

glm::ivec2 chunkOf(glm::vec3 p, Model model) {
    const double side = model == Model::GrassA || model == Model::GrassB ? 16.0 : kPlantChunk;
    return {int(std::floor(p.x / side)), int(std::floor(p.z / side))};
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

}              

struct TreeDimensions {
    float radius = 0.f, reach = 0.f, height = 0.f;
};

static TreeDimensions dimensions(Model model) {
    static const auto trees = [] {
        std::array<TreeDimensions, kFirstBush> out{};
        for (int i = 0; i < kFirstBush; ++i) {
            const auto mesh = plantMesh(Model(i), 0);
            const auto bounds = impostorFrame(mesh);
            auto& d = out[std::size_t(i)];
            d.radius = bounds.radius;
            d.height = bounds.top;
            for (const auto& v : mesh) d.reach = std::max(d.reach, glm::length(glm::vec2(v.pos.x, v.pos.z)));
        }
        return out;
    }();
    return int(model) < kFirstBush ? trees[std::size_t(model)] : TreeDimensions{};
}

float crownReach(Model m) { return dimensions(m).reach; }
float crownRadius(Model m) { return dimensions(m).radius; }
float matureScale(Model m, float metres) { return metres / std::max(dimensions(m).height, 1.f); }

ImpostorFrame impostorFrame(const std::vector<Vertex>& lod0) {
    ImpostorFrame f{0.0f, 1e9f, -1e9f};
    for (const Vertex& v : lod0) {
        f.radius = std::max({f.radius, std::abs(v.pos.x), std::abs(v.pos.z)});
        f.bottom = std::min(f.bottom, v.pos.y);
        f.top = std::max(f.top, v.pos.y);
    }
    return f;
}

std::vector<Vertex> treeFinish(std::vector<Vertex> mesh, Model model) {
    const bool oak = model == Model::LiveOakA || model == Model::LiveOakB;
    for (auto& v : mesh) {
        if (oak) { v.pos.x *= .5f; v.pos.z *= .5f; v.normal = glm::normalize(v.normal * glm::vec3(2, 1, 2)); }
        if (v.material == std::uint32_t(Material::Bark))
            v.windowId = model >= Model::PineA ? 1u : model >= Model::PalmA ? 2u : 0u;
    }
    return mesh;
}
std::vector<Vertex> plantMesh(Model m, int lod) {
    if (lod == 2) return hasImpostor(m) ? billboard(m) : std::vector<Vertex>{};
                                                                                         
    if (lod == 1 && hasImpostor(m)) {
        const auto detailed = plantMesh(m, 0);
        std::vector<std::size_t> cards;
        float stemHeight = 0.0f;
        for (const auto& v : detailed)
            if (v.material == std::uint32_t(Material::Bark)) stemHeight = std::max(stemHeight, v.pos.y);
        for (std::size_t i = 0; i + 5 < detailed.size(); i += 6) {
            const auto& v = detailed[i];
            const auto pattern = v.windowId & 15u;
            if (v.material == std::uint32_t(Material::Leaves) &&
                (pattern == plant::kBroadleaf || pattern == plant::kSmallLeaves ||
                 pattern == plant::kNeedles || pattern == plant::kFrond)) cards.push_back(i);
        }
        std::vector<Vertex> medium;
        const plant::Brush bark{Material::Bark, {1, 1, 1}, m >= Model::PineA ? 1u : m >= Model::PalmA ? 2u : 0u};
        const float radius = m == Model::LiveOakA || m == Model::LiveOakB ? 0.25f : 0.23f;
        plant::tube(medium, {0, -0.4f, 0}, {0, stemHeight, 0}, radius, radius * 0.2f, 5, bark);

        for (Vertex& v : medium) v.color *= v.pos.y > 0.0f ? 0.62f : 0.80f;
        for (const Vertex& v : detailed)
            if (v.material == std::uint32_t(Material::Leaves) && (v.windowId & 15u) == plant::kMoss)
                medium.push_back(v);
        // Fill the shaded core from three directions. Keep palm fronds separate.
        const bool palm = m >= Model::PalmA && m < Model::PineA;
        if (!palm && !cards.empty()) {
            glm::vec3 lo(1e6f), hi(-1e6f);
            for (const auto i : cards) {
                const auto centre = (detailed[i].pos + detailed[i + 2].pos) * .5f;
                lo = glm::min(lo, centre);
                hi = glm::max(hi, centre);
            }
            const auto centre = (hi + lo) * .5f;
            const auto radii = (hi - lo) * .5f;
            const bool pine = m >= Model::PineA;
            for (int k = 0; k < 3; ++k) {
                const float a = float(k) * 1.04719755f;
                const auto axis = glm::vec3(std::cos(a), 0, std::sin(a));
                const auto right = axis * radii * (pine ? .74f : .91f);
                const auto up = glm::vec3(0, .94f * radii.y, 0);
                const auto& src = detailed[cards[cards.size() * k / 3]];
                for (int j : {0, 1, 2, 0, 2, 3}) {
                    const bool upper = j >= 2;
                    const float x = j == 0 || j == 3 ? -1.f : 1.f;
                    const auto p = centre + right * (upper && pine ? .3f*x : x) + (upper ? up : -up);
                    plant::vertex(medium, p, glm::normalize(p-centre), {x*.5f+.5f, float(upper)},
                                  {Material::Leaves, src.color * (upper ? .78f : .19f), src.windowId});
                }
            }
        }
        const std::size_t count = std::min(cards.size(), std::size_t(36));
        for (std::size_t k = 0; k < count; ++k) {
            const auto i = cards[(2*k+1)*cards.size()/(2*count)];
            const glm::vec3 centre = (detailed[i].pos + detailed[i + 2].pos) * 0.5f;
            float low = 1e9f, high = -1e9f;
            for (std::size_t j = 0; j < 6; ++j) {
                low = std::min(low, detailed[i + j].pos.y);
                high = std::max(high, detailed[i + j].pos.y);
            }
            for (std::size_t j = 0; j < 6; ++j) {
                Vertex v = detailed[i + j];

                const float height = (v.pos.y - low) / std::max(high - low, 0.01f);
                v.color *= glm::mix(0.28f, 1.0f, glm::smoothstep(0.0f, 0.85f, height));
                v.pos = centre + (v.pos - centre) * (palm ? 1.34f : 1.48f);
                medium.push_back(v);
            }
        }
        return medium;
    }
    if (isCar(m)) return carMesh(m, lod);
    if (m >= Model::Mailbox) return propMesh(m,lod);
    if (m == Model::Bench) {              
        std::vector<Vertex> out;
        MeshBuilder b(out);
        bench(b, glm::vec3(0.0f), {0.0f, 1.0f}, lod);
        return out;
    }
    switch (m) {
        case Model::BroadleafA: return treeFinish(broadleafTree(11, lod), m);
        case Model::BroadleafB: return treeFinish(broadleafTree(12, lod), m);
        case Model::BroadleafC: return treeFinish(broadleafTree(13, lod), m);
        case Model::LiveOakA: return treeFinish(liveOak(21, lod), m);
        case Model::LiveOakB: return treeFinish(liveOak(22, lod), m);
        case Model::PalmA: return treeFinish(palmTree(31, lod), m);
        case Model::PalmB: return treeFinish(palmTree(32, lod), m);
        case Model::PalmC: return treeFinish(palmTree(33, lod), m);
        case Model::PineA: return treeFinish(pineTree(41, lod), m);
        case Model::PineB: return treeFinish(pineTree(42, lod), m);
        case Model::PineC: return treeFinish(pineTree(43, lod), m);
        case Model::BushA: return roundBush(51, lod);
        case Model::BushB: return roundBush(52, lod);
        case Model::BushC: return roundBush(53, lod);
        case Model::AzaleaA: return azalea(61, lod);
        case Model::AzaleaB: return azalea(64, lod);
        case Model::PalmettoA: return palmetto(71, lod);
        case Model::PalmettoB: return palmetto(72, lod);
        case Model::GrassA: return grassTuft(81, lod);
        case Model::GrassB: return grassTuft(82, lod);
        case Model::Reeds: return reedClump(85, lod);
        case Model::CropStalks: return cropStalks(83, lod);
        case Model::CropHead: return cropHead(84, lod);
        default: return {};
    }
}

bool castsShadow(Model m) { return !isGrass(m); }

Instances packPlants(std::vector<Plant> plants) {
    const auto key = [](const Plant& p) {
        const glm::ivec2 c = chunkOf(p.pos, p.model);
        return std::tuple(int(p.model), c.y, c.x, p.pos.z, p.pos.x);
    };
    std::sort(plants.begin(), plants.end(),
              [&](const Plant& a, const Plant& b) { return key(a) < key(b); });
    Instances out;
    out.data.reserve(plants.size());
    for (const Plant& p : plants) {
        const glm::ivec2 c = chunkOf(p.pos, p.model);
        InstanceGroup* g = out.groups.empty() ? nullptr : &out.groups.back();
        if (!g || g->model != p.model || chunkOf(out.data[g->first].pos, p.model) != c) {
            out.groups.push_back({p.model, std::uint32_t(out.data.size()), 0, p.pos, p.pos, 0.0f});
            g = &out.groups.back();
        }
        ++g->count;
        g->lo = glm::min(g->lo, p.pos);
        g->hi = glm::max(g->hi, p.pos);
        g->maxScale = std::max(g->maxScale, p.scale);
        out.data.push_back({p.pos, p.yaw, p.tint, isCar(p.model) ? p.pitch : p.scale});
    }
    return out;
}

}                  
