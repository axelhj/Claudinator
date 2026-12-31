#pragma once

#include "cull.hpp"
#include "gen/plants.hpp"
#include "vertex_pack.hpp"

#include <algorithm>
#include <array>
#include <span>

namespace tree_batch {

// A single atlas draw can cross species. Keep the original packed vertex
// values, including the tighter trapezoid UVs and the palm's frond anchor.
// The near card has the same extents but a rectangular side.
struct AtlasFrame {
    glm::vec4 profile{}, sides{}, top{}, anchor{};
};

inline AtlasFrame atlasFrame(const pack::Mesh& mesh) {
    const auto at=[&](int i) { return pack::unpack(mesh.vertices.at(mesh.indices.at(i))); };
    const auto lo=at(0),hi=at(2),top=at(6);
    return {{lo.pos.x,hi.pos.x,lo.pos.y,hi.pos.y},
            {lo.uv.x,at(1).uv.x,hi.uv.x,at(5).uv.x},
            {-top.pos.x,top.pos.y,0.f,0.f},{lo.color,0.f}};
}

// Skip per-model tests only when the entire cell uses the side card.
// Require room at the fade boundaries for local/world float conversion.
inline bool wholeSide(const cull::Frustum& frustum,const cull::Aabb& cell,
                      glm::vec3 eye,glm::vec3 viewer,int phase,float farEdge,float scale) {
    if (phase>0) return false;
    const auto closest=eye-glm::clamp(eye,cell.min,cell.max);
    const auto run2=closest.x*closest.x+closest.z*closest.z;
    const float rise=std::max(0.f,eye.y-cell.min.y)+1.f;
    if (3.f*rise*rise>=run2) return false;
    const auto d=viewer-glm::clamp(viewer,cell.min,cell.max);
    if (d.x*d.x+d.z*d.z<=(farEdge+1.f)*(farEdge+1.f)) return false;
    const float start=gen::kTreeCanopyStart*scale+1.f,end=gen::kTreeCanopyEnd*scale-1.f;
    if (phase==0 && glm::dot(closest,closest)<start*start) return false;
    const auto farthest=glm::max(glm::abs(eye-cell.min),glm::abs(eye-cell.max));
    if (glm::dot(farthest,farthest)>=end*end) return false;
    for (const auto& p:frustum.planes) {
        const glm::vec3 corner{p.x>0 ? cell.min.x : cell.max.x,p.y>0 ? cell.min.y : cell.max.y,
                               p.z>0 ? cell.min.z : cell.max.z};
        if (glm::dot(glm::vec3(p),corner)+p.w<0.f) return false;
    }
    return true;
}

using AtlasFrames=std::array<AtlasFrame,gen::kFirstBush>;
using AtlasEnds=std::array<std::uint32_t,gen::kFirstBush>;

// Model groups form a sorted prefix. Missing species share the preceding
// limit, so four comparisons select the first exclusive end above a root.
inline AtlasEnds atlasEnds(std::span<const gen::InstanceGroup> groups) {
    AtlasEnds ends{};
    for (const auto& group:groups) {
        if (!gen::hasImpostor(group.model)) break;
        ends[int(group.model)]=group.first+group.count;
    }
    for (int i=1;i<gen::kFirstBush;++i) ends[i]=std::max(ends[i-1],ends[i]);
    return ends;
}

template<class Table>
void atlasTable(Table& table,const AtlasFrames& frames,const AtlasEnds& ends) {
    static_assert(std::tuple_size_v<Table> == 4*gen::kFirstBush);
    for (int i=0;i<gen::kFirstBush;++i) {
        table[i*4].value=frames[i].profile;
        table[i*4+1].value=frames[i].sides;
        table[i*4+2].value=frames[i].top;
        table[i*4+3].value={glm::vec3(frames[i].anchor),float(ends[i])};
    }
}

}
