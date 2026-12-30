#pragma once

#include "plan.hpp"
#include "gen/pond_surface.hpp"
#include "scene.hpp"

#include <algorithm>
#include <array>

namespace gen {

// Far terrain samples are up to 64 m apart. A flat disc would often be
// swallowed by a single coarse triangle, then pop into view when the
// detailed basin loads. Clip the distant water to the same ground mesh
// used by the road overlays. Only the nearest 2 km tiles need this.
inline void addFarPools(std::vector<Vertex>& out,const terrain::Island& land,
                        glm::dvec2 origin,double size,const TerrainSurface& surface) {
    const auto* pools=land.ponds().field();
    if (!pools || size>2048.) return;
    std::vector<glm::dvec2> rim;
    rim.reserve(12);
    pools->visit(land,origin,size,[&](const terrain::Pond& lake) {
        rim.clear();
        // An inscribed convex outline can be clipped without gaps at
        // triangle edges. Reserve the scalloped outline for close views.
        const glm::dvec2 side(-lake.axis.y,lake.axis.x);
        const int steps=lake.half.x>20. ? 12 : 8;
        for (int i=0;i<steps;++i) {
            const double a=i*(2.*std::numbers::pi/steps);
            rim.push_back(lake.centre-origin+lake.axis*(lake.half.x*std::cos(a))+
                          side*(lake.half.y*std::sin(a)));
        }
        drape::polygon(out,surface,rim,.11,[&](glm::dvec2 p,double y,glm::vec3) {
            return Vertex{{float(p.x),float(y),float(p.y)},{0,1,0},{lake.depth*.62f,0},
                          {1,1,1},std::uint32_t(Material::LakeWater),0};
        });
    });
}

inline void addLakeSurface(std::vector<Vertex>& out, const town::Plan& plan, glm::dvec2 origin, double size) {
    addPondSurface(out,plan.island().ponds(),origin,size);
    const auto& land=plan.island();
    if (const auto* pools=land.ponds().field();pools && size==grid::kCellSize)
        pools->visit(land,origin,size,[&](const terrain::Pond& lake) {
            const auto v=[&](glm::dvec2 p,float depth) {
                return Vertex{{float(p.x-origin.x),lake.surface,float(p.y-origin.y)},{0,1,0},{depth,0},
                              {1,1,1},std::uint32_t(Material::LakeWater),0};
            };
            const auto centre=v(lake.centre,lake.depth);
            const int n=lake.half.x>20. ? 32 : 20;
            const auto edge=[&](int i) {
                const auto a=i*(2.*std::numbers::pi/n);
                const auto point=lake.edge({std::cos(a),std::sin(a)});
                return v(point+glm::normalize(point-lake.centre)*2.,0.f);
            };
            auto last=edge(0);
            for (int i=1;i<=n;++i) {
                const auto next=edge(i);
                out.insert(out.end(),{centre,next,last});
                last=next;
            }
        });
    if (!plan.lake()) return;
    const auto& lake = *plan.lake();
    const auto lo = glm::max(origin, lake.lo), hi = glm::min(origin + size, lake.hi);
    if (glm::any(glm::greaterThanEqual(lo, hi))) return;
    const auto min = glm::ivec2((lo - lake.origin) / town::Lake::kPitch);
    const auto max = glm::ivec2((hi - lake.origin) / town::Lake::kPitch);
    const auto vertex = [&](int x, int z) {
        const auto p = lake.origin + glm::dvec2(x, z) * town::Lake::kPitch - origin;
        const float h = lake.depths[std::size_t(z * town::Lake::kSide + x)];
        return Vertex{{float(p.x), lake.surface, float(p.y)}, {0.0f, 1.0f, 0.0f}, {h, 0.0f},
                      {1.0f, 1.0f, 1.0f}, std::uint32_t(Material::LakeWater), 0};
    };
    const auto clip = [&](std::array<Vertex, 3> face) {
        std::array<Vertex, 4> wet;
        std::size_t n = 0;
        for (std::size_t i = 0; i < face.size(); ++i) {
            const auto& a = face[i];
            const auto& b = face[(i + 1) % face.size()];
            if (a.uv.x > 0.0f) wet[n++] = a;
            if ((a.uv.x > 0.0f) == (b.uv.x > 0.0f)) continue;
            auto edge = a;
            edge.pos = glm::mix(a.pos, b.pos, a.uv.x / (a.uv.x - b.uv.x));
            edge.pos.y = lake.surface;
            edge.uv.x = 0.0f;
            wet[n++] = edge;
        }
        for (std::size_t i = 1; i + 1 < n; ++i) out.insert(out.end(), {wet[0], wet[i], wet[i + 1]});
    };
    for (int z = min.y; z < max.y; ++z)
        for (int x = min.x; x < max.x; ++x) {
            const Vertex a = vertex(x, z), b = vertex(x + 1, z), c = vertex(x, z + 1), d = vertex(x + 1, z + 1);
            clip({a, c, b});
            clip({b, c, d});
        }
}

}                  
