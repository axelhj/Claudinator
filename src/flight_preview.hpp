#pragma once

#include "terrain.hpp"
#include "vertex_pack.hpp"

namespace world {

inline bool rapidFlight(glm::dvec3 travel,double dt) {
    return dt>0. && glm::dot(travel,travel)>1000.*1000.*dt*dt;
}

inline bool distantAhead(glm::dvec2 offset,glm::dvec2 forward) {
    const double along=glm::dot(offset,forward);
    return along>=2048. && 4.*along*along>=glm::dot(offset,offset);
}

// Snap in blocks of eight samples. The four extra rows on each side
// keep the clip distance covered until the next block is needed.
struct FlightPreview {
    glm::dvec2 centre{};
    double pitch=0.;
    bool operator==(const FlightPreview&) const = default;

    static FlightPreview around(glm::dvec2 eye,double range) {
        double step=1024.;
        while (16.*step<range) step*=2.;
        return {glm::round(eye/(8.*step))*(8.*step),step};
    }

    pack::Mesh mesh(const terrain::Island& land,grid::Bounds bounds) const {
        constexpr int radius=20, row=2*radius+1;
        pack::Mesh out;
        out.vertices.reserve(row*row);
        out.indices.reserve(6*(row-1)*(row-1));
        const auto low=land.desert() ? glm::vec3(.44f,.31f,.16f) : glm::vec3(.09f,.15f,.055f);
        for (int z=-radius;z<=radius;++z) for (int x=-radius;x<=radius;++x) {
            const auto local=glm::dvec2(x,z)*pitch;
            const auto p=centre+local;
            const bool inside=glm::all(glm::lessThanEqual(glm::abs(p),bounds.half()));
            const auto s=inside ? land.sample(p) : terrain::Sample{-80.,-pitch,{}};
            const auto tint=glm::mix(low,glm::vec3(.55f),glm::smoothstep(400.f,2000.f,float(s.height)));
            const float y=std::clamp(float(s.height)*.25f,1.f,120.f);
            // Interpolate signed shore distance across the coarse triangles.
            const float shore=float(std::clamp(s.shore/pitch,-1.,1.));
            const auto i=std::uint32_t(out.vertices.size());
            out.vertices.push_back(pack::vertex({{float(local.x),y,float(local.y)},{0,1,0},{0,shore},tint,
                                                std::uint32_t(Material::Ground)}));
            if (x>-radius && z>-radius)
                out.indices.insert(out.indices.end(),{i-row-1,i-1,i-row,i-row,i-1,i});
        }
        // Reuse the sampled grid. Its height is compressed to sit below
        // incoming tiles, so recover the original gradient for lighting.
        for (int z=1;z+1<row;++z) for (int x=1;x+1<row;++x) {
            const auto i=z*row+x;
            const auto y=[&](int k){return out.vertices[k].pos.y;};
            const auto n=glm::normalize(glm::vec3(y(i-1)-y(i+1),float(pitch*.5),y(i-row)-y(i+row)));
            out.vertices[i].normalMaterial=pack::octNormal(n) | (std::uint32_t(Material::Ground)<<24);
        }
        out.groundIndices=out.surfaceIndices=out.opaqueIndices=out.translucentOffset=out.indices.size();
        return out;
    }
};
}
