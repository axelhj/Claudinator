#include "vertex_pack.hpp"
#include "gen/airfield.hpp"
#include "gen/interior.hpp"
#include "gen/entry_light.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>

namespace pack {

namespace {
constexpr int kOctBits = 12;
constexpr float kOctMax = float((1 << kOctBits) - 1);
}              

std::uint32_t smallFloat(float v, int mantissa) {
    if (!(v > 0.0f)) return 0;             
    const std::uint32_t one = 1u << mantissa;
    const std::uint32_t largest = (30u << mantissa) | (one - 1);
    int e = 0;
    const float m = std::frexp(v, &e);                             
    int exponent = e - 1 + 15;                                             
    if (exponent <= 0)                                                                          
        return std::uint32_t(std::lround(std::ldexp(v, 14 + mantissa)));
    std::uint32_t frac = std::uint32_t(std::lround((2.0f * m - 1.0f) * float(one)));
    if (frac == one) {
        frac = 0;
        ++exponent;
    }
    if (exponent >= 31) return largest;
    return std::uint32_t(exponent) << mantissa | frac;
}

float unSmallFloat(std::uint32_t bits, int mantissa) {
    const std::uint32_t frac = bits & ((1u << mantissa) - 1), exponent = bits >> mantissa;
    if (exponent == 0) return std::ldexp(float(frac), -14 - mantissa);
    return std::ldexp(1.0f + std::ldexp(float(frac), -mantissa), int(exponent) - 15);
}

std::uint32_t octNormal(glm::vec3 n) {
    const float sum = std::abs(n.x) + std::abs(n.y) + std::abs(n.z);
    if (!(sum > 0.0f)) n = {0.0f, 0.0f, 1.0f};
    else n /= sum;
    glm::vec2 p(n.x, n.y);
    if (n.z < 0.0f)
        p = (1.0f - glm::abs(glm::vec2(p.y, p.x))) *
            glm::vec2(p.x >= 0.0f ? 1.0f : -1.0f, p.y >= 0.0f ? 1.0f : -1.0f);
    const auto q = [](float f) {
        return std::uint32_t(std::lround(std::clamp(f * 0.5f + 0.5f, 0.0f, 1.0f) * kOctMax));
    };
    return q(p.x) | q(p.y) << kOctBits;
}

glm::vec3 unOctNormal(std::uint32_t bits) {                           
    const glm::vec2 f = glm::vec2(float(bits & 0xfffu), float(bits >> kOctBits & 0xfffu)) /
                            kOctMax * 2.0f - 1.0f;
    glm::vec3 n(f, 1.0f - std::abs(f.x) - std::abs(f.y));
    const float t = std::max(-n.z, 0.0f);
    n.x += n.x >= 0.0f ? -t : t;
    n.y += n.y >= 0.0f ? -t : t;
    return glm::normalize(n);
}

PackedVertex vertex(const Vertex& v) {
    return {v.pos, v.uv, octNormal(v.normal) | std::min(v.material, 255u) << 24,
            smallFloat(v.color.r, 6) | smallFloat(v.color.g, 6) << 11 |
                smallFloat(v.color.b, 5) << 22,
            v.windowId};
}

Vertex unpack(const PackedVertex& p) {
    const glm::vec3 color(unSmallFloat(p.color & 0x7ffu, 6), unSmallFloat(p.color >> 11 & 0x7ffu, 6),
                          unSmallFloat(p.color >> 22, 5));
    return {p.pos, unOctNormal(p.normalMaterial & 0xffffffu), p.uv, color, p.normalMaterial >> 24,
            p.windowId};
}

std::vector<PackedVertex> vertices(const std::vector<Vertex>& v) {
    std::vector<PackedVertex> out;
    out.reserve(v.size());
    for (const Vertex& x : v) out.push_back(vertex(x));
    return out;
}

Mesh indexed(const std::vector<Vertex>& triangles) {
    Mesh m;
    m.indices.reserve(triangles.size());
    // Four corners per pair of triangles for the common flat quad.
    m.vertices.reserve(triangles.size()/3*2);
                                                                                         
    constexpr std::uint32_t kEmpty = 0xffffffffu;
    const std::size_t size = std::bit_ceil(std::max<std::size_t>(16, triangles.size() * 2));
    std::vector<std::uint32_t> table(size, kEmpty);
    // A flat triangle has one normal and tint. The next triangle of a
    // quad often shares both. Only reuse the encoded attributes when
    // their input bytes match, never a position, UV or window number.
    PackedVertex p{};
    const Vertex* last=nullptr;
    for (const Vertex& v : triangles) {
        if (last && last->material==v.material &&
            !std::memcmp(&v.normal,&last->normal,sizeof(v.normal)) &&
            !std::memcmp(&v.color,&last->color,sizeof(v.color))) {
            p.pos=v.pos;
            p.uv=v.uv;
            p.windowId=v.windowId;
        } else p=vertex(v);
        last=&v;
        std::uint64_t words[4];
        std::memcpy(words, &p, sizeof(p));
        std::uint64_t h = 0x9e3779b97f4a7c15ull;
        for (std::uint64_t w : words) h = (h ^ w) * 0xff51afd7ed558ccdull, h ^= h >> 32;
        std::size_t slot = h & (size - 1);
        while (table[slot] != kEmpty &&
               std::memcmp(&m.vertices[table[slot]], &p, sizeof(p)) != 0)
            slot = (slot + 1) & (size - 1);
        if (table[slot] == kEmpty) {
            table[slot] = std::uint32_t(m.vertices.size());
            m.vertices.push_back(p);
        }
        m.indices.push_back(table[slot]);
    }
    return m;
}

Mesh indexedCell(const std::vector<Vertex>& triangles, std::vector<cull::Building> buildings) {
    Mesh mesh = indexed(triangles);
    std::vector<std::uint32_t> ground, pavement, cutouts, translucent;
    std::size_t ordinary = 0, next = 0;
    for (std::size_t i = 0; i < mesh.indices.size(); i += 3) {
        // Track the original contiguous span through the material partition.
        // Cutouts, windows and road triangles keep their existing draw order.
        if (next<buildings.size() && i==buildings[next].first)
            buildings[next].first=std::uint32_t(ordinary);
        const auto material = Material(triangles[i + 2].material);                          
        if (material==Material::Lamp && triangles[i+2].windowId==gen::kEntryLight) {
            const auto a=triangles[i].pos,b=triangles[i+1].pos,c=triangles[i+2].pos;
            const auto lamp=(glm::min(a,glm::min(b,c))+glm::max(a,glm::max(b,c)))*.5f;
            if (mesh.lamps.empty() || glm::distance(glm::vec3(mesh.lamps.back()),lamp)>.87f)
                mesh.lamps.emplace_back(lamp,.68f);
        }
        if (material==Material::Glass && (triangles[i+2].windowId&0xf0000001u)==0x20000001u) {
            const auto& a=triangles[i];
            const auto& b=triangles[i+1];
            const auto& c=triangles[i+2];
            const auto boxMin=glm::min(glm::min(a.pos,b.pos),c.pos);
            const auto boxMax=glm::max(glm::max(a.pos,b.pos),c.pos);
            if (boxMax.y-boxMin.y>1.3f && std::abs(c.normal.y)<.2f) {
                const auto lamp=(boxMin+boxMax)*.5f+.61f*c.normal;
                if (mesh.lamps.empty() || glm::distance(glm::vec3(mesh.lamps.back()),lamp)>3.65f)
                    mesh.lamps.emplace_back(lamp,.62f);
            }
        }
        if (material == Material::Ground) {
            ground.insert(ground.end(), mesh.indices.begin() + i, mesh.indices.begin() + i + 3);
        } else if (material == Material::Asphalt || material == Material::DirtTrack ||
                   (material == Material::Concrete && triangles[i + 2].windowId == gen::kAirfieldPavement)) {
            pavement.insert(pavement.end(), mesh.indices.begin() + i, mesh.indices.begin() + i + 3);
        } else if (material == Material::Leaves) {
            cutouts.insert(cutouts.end(), mesh.indices.begin() + i, mesh.indices.begin() + i + 3);
        } else if (material == Material::Crop || material == Material::Fence ||
                   material == Material::CarGlass || material == Material::Impostor ||
                   (material == Material::Glass && triangles[i + 2].windowId == gen::kIndoorSurface) ||
                   (material == Material::LakeWater && triangles[i + 2].windowId == 1u)) {
            translucent.insert(translucent.end(), mesh.indices.begin() + i, mesh.indices.begin() + i + 3);
        } else {
            for (std::size_t j = 0; j < 3; ++j)
                mesh.indices[ordinary++] = mesh.indices[i + j];
        }
        if (next<buildings.size() && i+3==buildings[next].end)
            buildings[next++].end=std::uint32_t(ordinary);
    }
    mesh.groundIndices = ground.size();
    mesh.surfaceIndices = ground.size() + pavement.size();
    mesh.opaqueIndices = ordinary + mesh.surfaceIndices;
    if (next==buildings.size()) {
        for (auto& b : buildings) {
            b.first+=std::uint32_t(mesh.surfaceIndices);
            b.end+=std::uint32_t(mesh.surfaceIndices);
        }
        mesh.buildings=std::move(buildings);
    }
    if (mesh.surfaceIndices) {
        std::copy_backward(mesh.indices.begin(), mesh.indices.begin() + ordinary, mesh.indices.begin() + mesh.opaqueIndices);
        std::copy(ground.begin(), ground.end(), mesh.indices.begin());
        std::copy(pavement.begin(), pavement.end(), mesh.indices.begin() + mesh.groundIndices);
    }
    std::copy(cutouts.begin(), cutouts.end(), mesh.indices.begin() + mesh.opaqueIndices);
    mesh.translucentOffset = mesh.opaqueIndices + cutouts.size();
    std::copy(translucent.begin(), translucent.end(), mesh.indices.begin() + mesh.translucentOffset);
    return mesh;
}

}                   
